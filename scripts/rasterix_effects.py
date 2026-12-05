"""Zybo's DS-specific RasterIX ABI. Apply to prepared copies only.

The matching FPGA and userspace must be rebuilt together. These are not generic
OpenGL changes: offscreen pixels are RGBA8888, and blending follows DS alpha.
"""
from pathlib import Path
from prepare_port import replace_once
from rasterix_shading import prepare_shading


def prepare_effects(source, dest):
    edited = set()
    def edit(path, replacements):
        target = dest / path
        text = (target if path in edited or (target.exists() and path.startswith('lib/')) else source / path).read_text()
        for before, after in replacements:
            text = replace_once(text, before, after)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, newline='\n')
        edited.add(path)

    # Page-table writes invalidate every cached virtual texel. Keep tags in
    # unreset RAM and clear only the valid bits, in parallel, on a map change.
    edit('rtl/RasterIX/TextureCacheDirectMappedController.v', [
        ('reg [TAG_ENTRY_WIDTH - 1 : 0]   rTagEntries [0 : CACHE_LINES - 1];',
         'reg [TAG_WIDTH - 1 : 0] rTags [0 : CACHE_LINES - 1];\n    reg [CACHE_LINES - 1 : 0] rValid;'),
        ('    reg [INDEX_WIDTH - 1 : 0]       rI;', ''),
        ("rI <= { INDEX_WIDTH { 1'b0 } };\n            rSkidValid <= 1'b0;",
         "rValid <= 0;\n            rSkidValid <= 1'b0;"),
        ("""                rInvalidate <= 1'b1;
                if (rI != { INDEX_WIDTH { 1'b1 } })
                begin
                    rI <= rI + 1'b1;
                    rTagEntries[rI] <= { TAG_ENTRY_WIDTH { 1'b0 } };
                end
                else
                begin
                    rTagEntries[rI] <= { TAG_ENTRY_WIDTH { 1'b0 } };
                    rInvalidate <= 1'b0;
                    rI <= { INDEX_WIDTH { 1'b0 } };
                    s_tc_ready <= !rSkidValid;
                end""",
         """                rValid <= 0;
                rInvalidate <= 1'b0;
                s_tc_ready <= !rSkidValid;"""),
        ("""                if (m_tc_valid && m_tc_ready)
                begin
                    m_tc_valid <= 1'b0;""",
         """                if (m_tc_valid && m_tc_ready)
                begin
                    rLoadLinePending <= 1'b0;
                    m_tc_valid <= 1'b0;"""),
        ('TagMatch(rTagEntries[GetIndexFromAddress(wAddr)], wAddr)',
         'TagMatch({rValid[GetIndexFromAddress(wAddr)], rTags[GetIndexFromAddress(wAddr)]}, wAddr)'),
        ("rTagEntries[GetIndexFromAddress(wAddr)] <= { 1'b1, GetTagFromAddress(wAddr) };",
         "rValid[GetIndexFromAddress(wAddr)] <= 1'b1;\n                    rTags[GetIndexFromAddress(wAddr)] <= GetTagFromAddress(wAddr);")])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.hpp', [
        ('Framebuffer<uint16_t> m_colorBuffer', 'Framebuffer<uint32_t> m_colorBuffer')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizerHelpers.hpp', [
        ('[[maybe_unused]] static float deserializeDepth', '''// FPGA memory word is R:G:B:A (alpha in low byte).
[[maybe_unused]] static uint32_t serializeToRgba8888(const Vec4iColorRGBA& c)
{
    return (uint32_t(c[0])<<24) | (uint32_t(c[1])<<16) | (uint32_t(c[2])<<8) | uint32_t(c[3]);
}
[[maybe_unused]] static Vec4iColorRGBA deserializeFromRgba8888(uint32_t c)
{
    return {int16_t(c>>24), int16_t((c>>16)&255), int16_t((c>>8)&255), int16_t(c&255)};
}
[[maybe_unused]] static float deserializeDepth''')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.cpp', [
        ('deserializeFromRgb565(m_colorBuffer.readFragment', 'deserializeFromRgba8888(m_colorBuffer.readFragment'),
        ('serializeToRgb565(finalColor)', 'serializeToRgba8888(finalColor)'),
        ('serializeToRgb565(reg.getColor())', 'serializeToRgba8888(reg.getColor())'),
        ('''m_colorBuffer.setMask(softwarerasterizerhelpers::convertColorMask(
        reg.getColorMaskR(),
        reg.getColorMaskG(),
        reg.getColorMaskB(),
        reg.getColorMaskA(),
        DevicePixelFormat::RGB565));''', '''m_colorBuffer.setMask((reg.getColorMaskR() ? 0xff000000u : 0) |
        (reg.getColorMaskG() ? 0x00ff0000u : 0) | (reg.getColorMaskB() ? 0x0000ff00u : 0) |
        (reg.getColorMaskA() ? 0x000000ffu : 0));''')])
    edit('lib/gl/renderer/softwarerasterizer/BlendFunc.hpp', [
        ('''        if (!m_enable)
            return src;

        const Vec4iColorRGBA srcFactor = m_sFactorFn(src, dst);
        const Vec4iColorRGBA dstFactor = m_dFactorFn(src, dst);
        Vec4iColorRGBA result = src * srcFactor + dst * dstFactor;
        result.clamp(Vec4iColorRGBA::Zero, Vec4iColorRGBA::FracMax);

        return result;''', '''        const unsigned a = (src[3]*31+127)/255;
        if (!m_enable || a == 31 || dst[3] == 0) return src;
        Vec4iColorRGBA result = src;
        for (unsigned i=0;i<3;++i) result[i] = (src[i]*(a+1) + dst[i]*(31-a)) >> 5;
        result[3] = std::max(src[3], dst[3]);
        return result;''')])
    edit('rtl/RasterIX/RasterIXCoreEF.v', [
        ('localparam PIXEL_WIDTH = 16, // Only RGB565 is supported', 'localparam PIXEL_WIDTH = 32, // Zybo DS offscreen RGBA8888'),
        ('.s_frag_wstrb({ (PIXEL_WIDTH / 8) { m_depth_wstrb } })', '.s_frag_wstrb({ (DEPTH_WIDTH / 8) { m_depth_wstrb } })'),
        ('.s_frag_wdata(XXX2RGB565(ColorBufferReduceVec(m_color_wdata)))', '.s_frag_wdata(m_color_wdata)'),
        ('.s_frag_wstrb({ (PIXEL_WIDTH / 8) { &ColorBufferReduceMask(m_color_wstrb) } })', '.s_frag_wstrb(m_color_wstrb)'),
        ('.m_color_rdata(ColorBufferExpandVec(RGB5652XXX(m_color_rdata), DEFAULT_ALPHA_VAL))', '.m_color_rdata(m_color_rdata)')])
    edit('rtl/RasterIX/PerFragmentPipeline.v', [('    ColorBlender #(', '    ZyboDsBlend #(')])
    prepare_stencil(edit)
    prepare_shading(edit, dest)
    # Nearest-neighbor textures still require DDR fetches. Upstream gates both
    # cache readers on the bilinear-filter hardware option, so our filtering=0
    # build treats every lookup as a cache hit and samples uninitialized BRAM.
    edit('rtl/RasterIX/RasterIXRenderCore.v', [
        ('wire textureCacheEnableTmu0 = ENABLE_TEXTURE_FILTERING &&',
         'wire textureCacheEnableTmu0 ='),
        ('wire textureCacheEnableTmu1 = ENABLE_TEXTURE_FILTERING &&',
         'wire textureCacheEnableTmu1 =')])
    # Use the warning spelling supported by Ubuntu 22.04's Verilator 4 as well
    # as current releases. Simulation/synthesis logic is unchanged.
    edit('rtl/RasterIX/AttributeInterpolationX.v', [
        ('lint_off WIDTHTRUNC','lint_off WIDTH'),('lint_on WIDTHTRUNC','lint_on WIDTH')])
    edit('rtl/RasterIX/RasterizerCommands.vh', [])
    # Upstream allocates only nine LOD slots even when mipmaps are disabled;
    # getLevels() still visits them while uploading a large base texture.
    edit('lib/gl/renderer/TextureObject.hpp', [('MAX_LOD { 9 }','MAX_LOD { 11 }')])
    # StreamFramebuffer has no RAW hazard protection. Alpha and shadow draws
    # revisit the same pixels, so drain earlier fragments and AXI writes first.
    edit('rtl/RasterIX/CommandParser.v', [
        ('&& (triangleFastPath || !pixelInPipeline)',
         '&& !pixelInPipeline && !framebufferWritesPending && !textureMemoryTransactionsPending')])


def prepare_stencil(edit):
    # Eight-bit DS stencil in one 32-bit register: compact the only test/write
    # masks used by this backend into two-bit selectors. Reject other masks.
    edit('lib/gl/renderer/registers/StencilReg.hpp', [
        ('#include <cstdint>', '#include <cstdint>\n#include <stdexcept>'),
        ('MAX_STENCIL_VAL { 0xf }', 'MAX_STENCIL_VAL { 0xff }'),
        ('m_regVal.fields.mask = (std::min)(val, MAX_STENCIL_VAL)', 'm_regVal.fields.mask = encodeMask(val, false)'),
        ('m_regVal.fields.stencilMask = (std::min)(val, MAX_STENCIL_VAL)', 'm_regVal.fields.stencilMask = encodeMask(val, true)'),
        ('return m_regVal.fields.mask;', 'return decodeMask(m_regVal.fields.mask, false);'),
        ('return m_regVal.fields.stencilMask;', 'return decodeMask(m_regVal.fields.stencilMask, true);'),
        ('mask { 0xf }', 'mask { 0 }'), ('stencilMask { 0xf }', 'stencilMask { 0 }'),
        ('uint32_t mask : 4;', 'uint32_t mask : 2;'), ('uint32_t ref : 4;', 'uint32_t ref : 8;'),
        ('uint32_t clearStencil : 4;', 'uint32_t clearStencil : 8;'),
        ('uint32_t stencilMask : 4;', 'uint32_t stencilMask : 2;'),
        ('    union RegVal', '''    static uint8_t decodeMask(unsigned v, bool write) {
        const uint8_t masks[2][4]={{0xff,0x7f,0xbf,0x80},{0xff,0x7f,0x80,0}};
        return masks[write][v];
    }
    static unsigned encodeMask(uint8_t v, bool write) {
        for(unsigned i=0;i<4;++i) if(decodeMask(i,write)==v) return i;
        throw std::runtime_error("unsupported Zybo DS stencil mask");
    }
    union RegVal''')])
    edit('lib/gl/renderer/softwarerasterizer/StencilOp.hpp', [('MAX_STENCIL_VALUE { 15 }','MAX_STENCIL_VALUE { 255 }')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.hpp', [
        ('TestFunc<uint8_t> m_stencilFunc {};','TestFunc<uint8_t> m_stencilFunc {};\n    uint8_t m_stencilTestMask = 255;')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.cpp', [
        ('m_stencilFunc.check(stencil)', 'm_stencilFunc.check(stencil & m_stencilTestMask)'),
        ('m_stencilFunc.setReferenceValue(reg.getRef() & reg.getStencilMask());',
         'm_stencilTestMask = reg.getMask();\n    m_stencilFunc.setReferenceValue(reg.getRef() & reg.getMask());'),
        ('''            if (m_stencilOp.getEnable())
            {
                const uint8_t newStencilValue = m_stencilOp.op(stencil, zPass, stencilPass);
                m_stencilBuffer.writeFragment(newStencilValue, fmd.index, fmd.spx, fmd.spy);
            }

            if (zPass && stencilPass)''', '''            // Texture/alpha rejection must precede stencil writes, including
            // the masked draws used to preserve fractional texture alpha.
            if (true)'''),
        ('''                if (m_alphaFunc.check(texEnvTexel1[3]))
                {''', '''                if (m_alphaFunc.check(texEnvTexel1[3]))
                {
                    if (m_stencilOp.getEnable()) {
                        m_stencilBuffer.writeFragment(m_stencilOp.op(stencil,zPass,stencilPass), fmd.index,fmd.spx,fmd.spy);
                    }
                    if (!(zPass && stencilPass)) { m_rasterizer.walk(); continue; }''')])
    defs=[]
    for name,width in [('MASK',2),('REF',8),('CLEAR_STENICL',8),('STENICL_MASK',2)]:
        defs.append((f'RENDER_CONFIG_STENCIL_BUFFER_{name}_SIZE = 4;',f'RENDER_CONFIG_STENCIL_BUFFER_{name}_SIZE = {width};'))
    defs.append(('localparam STENCIL_OP_KEEP = 0;', '''function [7:0] zyboStencilTestMask;
    input [1:0] selector;
    begin case(selector)
        0: zyboStencilTestMask=8'hff; 1: zyboStencilTestMask=8'h7f;
        2: zyboStencilTestMask=8'hbf; 3: zyboStencilTestMask=8'h80;
    endcase end
endfunction
function [7:0] zyboStencilWriteMask;
    input [1:0] selector;
    begin case(selector)
        0: zyboStencilWriteMask=8'hff; 1: zyboStencilWriteMask=8'h7f;
        2: zyboStencilWriteMask=8'h80; 3: zyboStencilWriteMask=0;
    endcase end
endfunction
localparam STENCIL_OP_KEEP = 0;'''))
    edit('rtl/RasterIX/RegisterAndDescriptorDefines.vh',defs)
    edit('rtl/RasterIX/RasterIXCoreEF.v', [
        ('localparam STENCIL_WIDTH = 4,','localparam STENCIL_WIDTH = 8,'),
        ('.s_frag_wstrb(&m_stencil_wstrb)', '.s_frag_wstrb(|m_stencil_wstrb)')])
    edit('rtl/RasterIX/RasterIXRenderCore.v', [
        ('localparam STENCIL_WIDTH = 4,','localparam STENCIL_WIDTH = 8,'),
        ('confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_POS +: RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_SIZE - (RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_SIZE - STENCIL_WIDTH)]',
         'zyboStencilWriteMask(confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_POS +: 2])')])
    edit('rtl/RasterIX/PerFragmentPipeline.v', [
        ('parameter STENCIL_WIDTH = 4,','parameter STENCIL_WIDTH = 8,'),
        ('confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_MASK_POS +: RENDER_CONFIG_STENCIL_BUFFER_MASK_SIZE - (STENCIL_WIDTH - RENDER_CONFIG_STENCIL_BUFFER_MASK_SIZE)]',
         'zyboStencilTestMask(confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_MASK_POS +: 2])'),
        ('.enable(confFeatureEnable[RENDER_CONFIG_FEATURE_ENABLE_STENCIL_TEST_POS])',
         '.enable(confFeatureEnable[RENDER_CONFIG_FEATURE_ENABLE_STENCIL_TEST_POS] && step1_alphaTestTmp)'),
        ('    ValueDelay #(\n        .VALUE_SIZE(STENCIL_WIDTH), \n        .DELAY(1)\n    ) step1_stencilDelay', '''    wire [7:0] zyboWriteMask = zyboStencilWriteMask(confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_POS +: 2]);
    wire [7:0] zyboOldStencil;
    ValueDelay #(.VALUE_SIZE(8), .DELAY(1)) zyboOldStencilDelay
        (.clk(aclk), .ce(ce), .in(step1_destinationStencil), .out(zyboOldStencil));
    ValueDelay #(
        .VALUE_SIZE(STENCIL_WIDTH),
        .DELAY(1)
    ) step1_stencilDelay'''),
        ('.in(step1_stencilTmp)', '.in((step1_stencilTmp & zyboWriteMask) | (zyboOldStencil & ~zyboWriteMask))')])
