"""Prepare an offscreen RasterIX copy; never edit pinned upstream sources."""
from pathlib import Path
import shutil
from prepare_port import replace_once
from rasterix_effects import prepare_effects

ROOT = Path(__file__).resolve().parents[1]

def patch_vertex_batch(header, source):
    header = replace_once(header, '    bool drawObj(const RenderObj& obj);', '''    bool drawObj(const RenderObj& obj);
    // Predecoded attributes avoid immediate-mode queues and generic array fetch.
    bool drawVertices(tcb::span<const VertexParameter> vertices, DrawMode mode);''')
    source = replace_once(source, 'bool VertexPipeline::updatePipeline()', '''bool VertexPipeline::drawVertices(tcb::span<const VertexParameter> vertices, DrawMode mode)
{
    updateGlobalElementContext();
    if (!updatePipeline()) return false;
    m_primitiveAssembler.setDrawMode(mode);
    m_primitiveAssembler.setExpectedPrimitiveCount(vertices.size());
    for (std::size_t i = 0; i < RenderConfig::TMU_COUNT; ++i)
        m_elementLocalData.tmuEnabled[i] = m_renderer.featureEnable().getEnableTmu(i);
    m_renderer.setElementLocalContext(m_elementLocalData);
    m_renderer.drawNewElement();
    for (const auto& vertex : vertices)
        if (!m_renderer.pushVertex(vertex)) return false;
    return true;
}

bool VertexPipeline::updatePipeline()''')
    return header, source


def main():
    source = ROOT / "third_party/RasterIX"
    dest = ROOT / "build/prepared/RasterIX"
    vertex_header = Path("lib/gl/vertexpipeline/VertexPipeline.hpp")
    vertex_source = Path("lib/gl/vertexpipeline/VertexPipeline.cpp")
    batch_header, batch_source = patch_vertex_batch((source / vertex_header).read_text(), (source / vertex_source).read_text())
    path = Path("lib/gl/renderer/Renderer.cpp")
    text = (source / path).read_text()
    text = replace_once(text, '    setColorBufferAddress(RenderConfig::COLOR_BUFFER_LOC_1);',
        '    setColorBufferAddress(getCurrentColorBufferAddr(true));')
    text = replace_once(text, '''    setColorBufferAddress(RenderConfig::COLOR_BUFFER_LOC_0);
    swapScreenToNewColorBuffer();
    uploadDisplayList();
    switchDisplayLists();''', '''    // Zybo offscreen backend: never redirect HDMI to a DS-size render target.
    // readBackColorBuffer has already fenced and completed the final frame.
    m_device.blockUntilDeviceIsIdle();''')
    modelpath = Path("lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.cpp")
    model = (source / modelpath).read_text()
    model = replace_once(model, '''                const Vec4iColorRGBA texel1 = m_textureMapper[1].getTexel(interpolatedAttributes.tex[1].s, interpolatedAttributes.tex[1].t);
                const Vec4iColorRGBA texEnvTexel0 = m_texEnv[0].apply(interpolatedAttributes.color, texel0, interpolatedAttributes.color);
                const Vec4iColorRGBA texEnvTexel1 = m_texEnv[1].apply(texEnvTexel0, texel1, interpolatedAttributes.color);''', '''                const Vec4iColorRGBA texEnvTexel0 = m_texEnv[0].apply(interpolatedAttributes.color, texel0, interpolatedAttributes.color);
                Vec4iColorRGBA texEnvTexel1 = texEnvTexel0;
                if constexpr (RenderConfig::TMU_COUNT > 1) {
                    const Vec4iColorRGBA texel1 = m_textureMapper[1].getTexel(interpolatedAttributes.tex[1].s, interpolatedAttributes.tex[1].t);
                    texEnvTexel1 = m_texEnv[1].apply(texEnvTexel0, texel1, interpolatedAttributes.color);
                }''')
    model = replace_once(model, '    m_attributeInterpolator.setEnableTMU(1, reg.getEnableTmu(1));',
        '    if constexpr (RenderConfig::TMU_COUNT > 1) m_attributeInterpolator.setEnableTMU(1, reg.getEnableTmu(1));')
    texpath = Path("lib/gl/renderer/softwarerasterizer/TextureMap.hpp")
    tex = replace_once((source / texpath).read_text(), '        return pageOffset + offset;',
        '        return pageOffset - RenderConfig::GRAM_MEMORY_LOC + offset;')
    tex = replace_once(tex, '''        if (m_wrapModeS == TextureWrapMode::CLAMP_TO_EDGE)
        {
            return { static_cast<uint32_t>(std::clamp(sInt, static_cast<int32_t>(0), m_textureMaskW)),
                static_cast<uint32_t>(std::clamp(tInt, static_cast<int32_t>(0), m_textureMaskH)) };
        }
        // REPEAT - use bitmask for power-of-2 textures
        return { static_cast<uint32_t>(sInt & m_textureMaskW),
            static_cast<uint32_t>(tInt & m_textureMaskH) };''', '''        return {
            static_cast<uint32_t>(m_wrapModeS == TextureWrapMode::CLAMP_TO_EDGE
                ? std::clamp(sInt, 0, m_textureMaskW) : (sInt & m_textureMaskW)),
            static_cast<uint32_t>(m_wrapModeT == TextureWrapMode::CLAMP_TO_EDGE
                ? std::clamp(tInt, 0, m_textureMaskH) : (tInt & m_textureMaskH)) };''')
    attrpath = Path("lib/gl/renderer/softwarerasterizer/AttributeInterpolator.cpp")
    attr = (source / attrpath).read_text()
    for name in ("textures", "textureMipmap"):
        attr = replace_once(attr,
            f'    std::array<InterpolatedAttributesData::Texture, RenderConfig::TMU_COUNT> {name};',
            f'    std::array<InterpolatedAttributesData::Texture, RenderConfig::TMU_COUNT> {name} {{}};')
    shutil.copytree(source / "lib", dest / "lib", dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    shutil.copy2(source / "CMakeLists.txt", dest / "CMakeLists.txt")
    shutil.copy2(source / "LICENSE", dest / "LICENSE")
    (dest / path).write_text(text, newline="\n")
    (dest / modelpath).write_text(model, newline="\n")
    (dest / texpath).write_text(tex, newline="\n")
    (dest / attrpath).write_text(attr, newline="\n")
    (dest / vertex_header).write_text(batch_header, newline="\n")
    (dest / vertex_source).write_text(batch_source, newline="\n")
    # Vivado resolves quoted includes beside the including Verilog source.
    # Stage the whole directory so every module sees the prepared headers.
    shutil.copytree(source / "rtl/RasterIX", dest / "rtl/RasterIX", dirs_exist_ok=True)
    prepare_effects(source, dest)
    print(f"Prepared offscreen RasterIX at {dest}")

if __name__ == "__main__": main()
