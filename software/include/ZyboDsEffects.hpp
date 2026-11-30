// GPL-3.0-or-later. Command-model counterpart of ZyboDsToon/ZyboDsFog.
#pragma once
#include "math/ColorTypes.hpp"
#include "renderer/commands/FogLutStreamCmd.hpp"
namespace rr::softwarerasterizer {
class ZyboDsEffects {
    unsigned toon[32]{};
    unsigned density[32]{}, offset=0, shift=0;
    Vec4iColorRGBA fogColor{};
    static unsigned index(unsigned r) { return (r*31+127)/255; }
    Vec4iColorRGBA lookup(unsigned r) const {
        unsigned c=toon[index(r)];
        return {int16_t(((c&31)<<3)|((c&31)>>2)),
                int16_t((((c>>5)&31)<<3)|(((c>>5)&31)>>2)),
                int16_t((((c>>10)&31)<<3)|(((c>>10)&31)>>2)), 0};
    }
public:
    unsigned flags=0; // toon, highlight, alpha-only, W distance, final pass, rear-plane fog
    bool fogEnabled=false;
    void setFogColor(const Vec4iColorRGBA& c) { fogColor=c; }
    void setTables(const FogLutStreamCmd& cmd) {
        for(unsigned i=0;i<32;++i) {
            toon[i]=(uint32_t(cmd.getLutM(i))>>8)&32767;
            density[i]=uint32_t(cmd.getLutM(i))&127;
        }
        offset=uint32_t(cmd.getLutB(0))&32767;
        shift=(uint32_t(cmd.getLutB(0))>>16)&15;
    }
    Vec4iColorRGBA primary(Vec4iColorRGBA c) const {
        if (!(flags&1)) return c;
        auto t=lookup(c[0]);
        if(flags&2) t[0]=t[1]=t[2]=c[0];
        t[3]=c[3]; return t;
    }
    Vec4iColorRGBA highlight(Vec4iColorRGBA c, const Vec4iColorRGBA& original) const {
        if((flags&3)==3) {
            auto t=lookup(original[0]);
            for(unsigned i=0;i<3;++i) c[i]=std::min(255,int(c[i])+int(t[i]));
        }
        return c;
    }
    unsigned fogDepth(unsigned z, float inverseW) const {
        unsigned depth=z>>1;
        if(flags&8) {
            // Match the RTL's integer reciprocal of the supplied IEEE 1/W.
            uint32_t bits; std::memcpy(&bits,&inverseW,4);
            int power=153-int((bits>>23)&255);
            depth=power>39 ? 65535 : power<0 ? 0 :
                unsigned(std::min<uint64_t>(65535,(uint64_t(1)<<power)/((bits&0x7fffff)|0x800000)));
        }
        return depth;
    }
    Vec4iColorRGBA fog(unsigned depth, Vec4iColorRGBA c) const {
        unsigned step=1024u>>std::min(shift,10u);
        unsigned first=offset+step;
        unsigned delta=depth>first ? depth-first:0;
        unsigned i=std::min(31u,delta/step), next=std::min(31u,i+1);
        unsigned frac=i==31 ? 0 : delta%step;
        if(shift>10) { i=next=depth>offset ? 31:0; frac=0; }
        unsigned d=(density[i]*(step-frac)+density[next]*frac)/step;
        if(d==127) d=128;
        for(unsigned ch=(flags&4) ? 3:0;ch<4;++ch) c[ch]=(c[ch]*(128-d)+fogColor[ch]*d)>>7;
        return c;
    }
};
}
