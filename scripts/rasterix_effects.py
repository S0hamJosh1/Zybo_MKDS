"""Zybo's DS-specific RasterIX ABI. Apply to prepared copies only.

The matching FPGA and userspace must be rebuilt together. These are not generic
OpenGL changes: offscreen pixels are RGBA8888, and blending follows DS alpha.
"""
from pathlib import Path
from prepare_port import replace_once


def prepare_effects(source, dest):
    def edit(path, replacements):
        target = dest / path
        text = (target if target.exists() and path.startswith('lib/') else source / path).read_text()
        for before, after in replacements:
            text = replace_once(text, before, after)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, newline='\n')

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
