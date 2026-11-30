"""Prepare an offscreen RasterIX copy; never edit pinned upstream sources."""
from pathlib import Path
import shutil
from prepare_port import replace_once

ROOT = Path(__file__).resolve().parents[1]

def main():
    source = ROOT / "third_party/RasterIX"
    dest = ROOT / "build/prepared/RasterIX"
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
    shutil.copytree(source / "lib", dest / "lib", dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    shutil.copy2(source / "CMakeLists.txt", dest / "CMakeLists.txt")
    shutil.copy2(source / "LICENSE", dest / "LICENSE")
    (dest / path).write_text(text, newline="\n")
    (dest / modelpath).write_text(model, newline="\n")
    (dest / texpath).write_text(tex, newline="\n")
    print(f"Prepared offscreen RasterIX at {dest}")

if __name__ == "__main__": main()
