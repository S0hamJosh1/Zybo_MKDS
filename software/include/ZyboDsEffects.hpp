// GPL-3.0-or-later. Command-model counterpart of ZyboDsToon/ZyboDsFog.
#pragma once
#include "math/ColorTypes.hpp"
#include "renderer/commands/FogLutStreamCmd.hpp"
namespace rr::softwarerasterizer {
class ZyboDsEffects {
    unsigned toon[32]{};
    static unsigned index(unsigned r) { return (r*31+127)/255; }
    Vec4iColorRGBA lookup(unsigned r) const {
        unsigned c=toon[index(r)];
        return {int16_t(((c&31)<<3)|((c&31)>>2)),
                int16_t((((c>>5)&31)<<3)|(((c>>5)&31)>>2)),
                int16_t((((c>>10)&31)<<3)|(((c>>10)&31)>>2)), 0};
    }
public:
    unsigned flags=0; // bit0 toon, bit1 highlight, bit2 alpha-only fog, bit3 W fog
    void setTables(const FogLutStreamCmd& cmd) {
        for(unsigned i=0;i<32;++i) toon[i]=(uint32_t(cmd.getLutM(i))>>8)&32767;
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
};
}
