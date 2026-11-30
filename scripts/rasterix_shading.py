"""DS table command and per-fragment toon shading for the pinned RasterIX core."""
from pathlib import Path
from rasterix_postfog import prepare_postfog


def prepare_shading(edit, dest):
    edit('lib/gl/renderer/registers/FeatureEnableReg.hpp', [
        ('    void setEnableFog', '''    void setDsShading(unsigned flags) { m_regVal.fields.dsShading = flags; }
    unsigned getDsShading() const { return m_regVal.fields.dsShading; }
    void setEnableFog'''),
        (', logicOp { false }', ', logicOp { false }, dsShading { 0 }, reserved { 0 }'),
        ('uint32_t logicOp : 1;', 'uint32_t logicOp : 1;\n            uint32_t dsShading : 6;\n            uint32_t reserved : 17;')])
    edit('lib/gl/pixelpipeline/FeatureEnable.hpp', [
        ('    void setEnableFog', '    void setDsShading(unsigned flags) { m_featureEnable.setDsShading(flags); }\n    void setEnableFog')])
    edit('lib/gl/renderer/commands/FogLutStreamCmd.hpp', [
        ('    FogLutStreamCmd(const CommandType,', '''    explicit FogLutStreamCmd(const FogLutDesc& ds) : m_lut(ds), m_payload(m_lut) {}

    FogLutStreamCmd(const CommandType,''')])
    edit('lib/gl/renderer/Renderer.hpp', [
        ('    bool setFogLut(', '''    bool setDsTables(const FogLutStreamCmd::FogLutDesc& data) { return addCommand(FogLutStreamCmd { data }); }
    bool setFogLut(''')])
    edit('lib/gl/pixelpipeline/Fogging.hpp', [
        ('    bool updateFogLut();', '''    bool setDsTables(const FogLutStreamCmd::FogLutDesc& data) {
        m_fogDirty = false;
        return m_renderer.setDsTables(data);
    }
    bool updateFogLut();''')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.hpp', [
        ('#include "Fog.hpp"', '#include "Fog.hpp"\n#include "ZyboDsEffects.hpp"'),
        ('    Fog m_fog {};', '    Fog m_fog {};\n    ZyboDsEffects m_ds {};')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.cpp', [
        ('    Fog::FogLut lut {};', '    m_ds.setTables(cmd);\n    Fog::FogLut lut {};'),
        ('    m_fog.setEnable(reg.getEnableFog());', '    m_ds.flags = reg.getDsShading();\n    m_ds.fogEnabled = reg.getEnableFog();\n    m_fog.setEnable(reg.getEnableFog());'),
        ('    m_fog.setFogColor(reg.getColor());', '    m_ds.setFogColor(reg.getColor());\n    m_fog.setFogColor(reg.getColor());'),
        ('if (m_alphaFunc.check(texEnvTexel1[3]))', 'if (texEnvTexel1[3] != 0 && m_alphaFunc.check(texEnvTexel1[3]))'),
        ('m_fog.calculateFog(interpolatedAttributes.depthW, texEnvTexel1)', 'texEnvTexel1'),
        ('const Vec4iColorRGBA texEnvTexel0 = m_texEnv[0].apply(interpolatedAttributes.color, texel0, interpolatedAttributes.color);', '''const auto primary = m_ds.primary(interpolatedAttributes.color);
                const Vec4iColorRGBA texEnvTexel0 = m_ds.highlight(m_texEnv[0].apply(primary, texel0, primary), interpolatedAttributes.color);''')])
    target = dest/'lib/gl/renderer/softwarerasterizer/ZyboDsEffects.hpp'
    target.write_text((Path(__file__).resolve().parents[1]/'software/include/ZyboDsEffects.hpp').read_text(), newline='\n')
    edit('rtl/RasterIX/PixelPipeline.v', [
        ('\n    TextureMappingUnit #(\n', '''
    wire [31:0] dsPrimary, dsHighlight;
    ZyboDsToon dsToon (
        .aclk(aclk), .resetn(resetn),
        .lutValid(s_fog_lut_axis_tvalid && s_fog_lut_axis_tready),
        .lutLast(s_fog_lut_axis_tlast), .lutData(s_fog_lut_axis_tdata),
        .enable(confFeatureEnable[9]), .highlight(confFeatureEnable[10]),
        .primary(step1_primaryColorTmp), .delayedPrimary(step1_primaryColor),
        .textured(step1_fragmentColor), .shadedPrimary(dsPrimary), .shadedColor(dsHighlight)
    );

    TextureMappingUnit #(
'''),
        ('.s_primaryColor(step1_primaryColorTmp)', '.s_primaryColor(dsPrimary)'),
        ('.s_previousColor(step1_primaryColorTmp)', '.s_previousColor(dsPrimary)'),
        ('assign step2_fragmentColor = step1_fragmentColor;', 'assign step2_fragmentColor = dsHighlight;'),
        ('            Fog #(', '            ZyboDsFog #(\n                .DEPTH_ONLY(1),'),
        ('.confFogColor(confFragmentPipelineFogColor),', '''.confFogColor(confFragmentPipelineFogColor),
                .confAlphaOnly(confFeatureEnable[11]), .confW(confFeatureEnable[12]),
                .s_depthZ(step2_depth), .m_fogDepth(dsFogDepth),'''),
        ('    wire [PIXEL_WIDTH - 1 : 0]              step3_fragmentColor;', '    wire [15:0] dsFogDepth;\n    wire [PIXEL_WIDTH - 1 : 0]              step3_fragmentColor;'),
        ('assign m_frag_tdepth = step3_depth;', '''wire [15:0] dsZ = step3_depth[31] ? 16'd0 : |step3_depth[30:16] ? 16'hffff:step3_depth[15:0];
    assign m_frag_tdepth = {dsFogDepth,dsZ};'''),
        ('''                    step2_depth,
                    step2_keep,
                    step2_last''', '''                    step2_depth,
                    (step2_keep && (step2_fragmentColor[7:0] != 0)),
                    step2_last''')])
    prepare_postfog(edit, dest)
