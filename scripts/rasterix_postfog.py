"""Final framebuffer fog and retained metadata. Patches apply after shading/stencil."""
import re


def prepare_postfog(edit, dest):
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.hpp', [
        ('Framebuffer<uint8_t> m_stencilBuffer', 'Framebuffer<uint32_t> m_stencilBuffer'),
        ('    ZyboDsEffects m_ds {};', '''    ZyboDsEffects m_ds {};
    uint32_t m_dsClearStencil=0, m_dsClearDepth=0;
    unsigned m_dsWriteMask=255;
    bool m_dsDepthWrite=false, m_dsColorWrite=false;''')])
    edit('lib/gl/renderer/softwarerasterizer/SoftwareRasterizationInstance.cpp', [
        ('            m_stencilBuffer.clear();', '''            m_stencilBuffer.setClearColor(m_dsClearStencil | ((m_ds.flags&32) ? 256u:0u) | ((m_dsClearDepth>>1)<<16));
            m_stencilBuffer.clear();'''),
        ('    m_depthBuffer.setClearColor(reg.getValue());', '    m_dsClearDepth=reg.getValue();\n    m_depthBuffer.setClearColor(reg.getValue());'),
        ('    m_stencilBuffer.setClearColor(reg.getClearStencil());', '    m_dsClearStencil=reg.getClearStencil();'),
        ('    m_stencilBuffer.setMask(reg.getStencilMask());', '    m_dsWriteMask=reg.getStencilMask();\n    m_stencilBuffer.setMask(0xffffffffu);'),
        ('    m_depthBuffer.setMask(softwarerasterizerhelpers::convertDepthMask(reg.getDepthMask()));', '''    m_dsDepthWrite=reg.getDepthMask();
    m_dsColorWrite=reg.getColorMaskR() || reg.getColorMaskG() || reg.getColorMaskB() || reg.getColorMaskA();
    m_depthBuffer.setMask(softwarerasterizerhelpers::convertDepthMask(reg.getDepthMask()));'''),
        ('const uint8_t stencil = m_stencilBuffer.readFragment(fmd.index);', '''uint32_t stencil = m_stencilBuffer.readFragment(fmd.index);
            if(m_ds.flags&16) {
                auto c=softwarerasterizerhelpers::deserializeFromRgba8888(m_colorBuffer.readFragment(fmd.index));
                if(stencil&256) c=m_ds.fog(stencil>>16,c);
                m_colorBuffer.writeFragment(softwarerasterizerhelpers::serializeToRgba8888(c),fmd.index,fmd.spx,fmd.spy);
                m_rasterizer.walk(); continue;
            }'''),
        ('m_stencilBuffer.writeFragment(m_stencilOp.op(stencil,zPass,stencilPass), fmd.index,fmd.spx,fmd.spy);', '''stencil=(stencil&~m_dsWriteMask) | (m_stencilOp.op(stencil,zPass,stencilPass)&m_dsWriteMask);
                        m_stencilBuffer.writeFragment(stencil, fmd.index,fmd.spx,fmd.spy);'''),
        ('                    const Vec4iColorRGBA foggedColor = texEnvTexel1;', '''                    if(m_dsColorWrite) {
                        const bool opaque=(unsigned(texEnvTexel1[3])*31+127)/255==31;
                        const bool flag=m_ds.fogEnabled && (opaque || (stencil&256));
                        unsigned fogDepth=m_dsDepthWrite ? m_ds.fogDepth(depthZ16,interpolatedAttributes.depthW):stencil>>16;
                        stencil=(stencil&255) | (flag ? 256u:0u) | (fogDepth<<16);
                        m_stencilBuffer.writeFragment(stencil,fmd.index,fmd.spx,fmd.spy);
                    }
                    const Vec4iColorRGBA foggedColor = texEnvTexel1;''')])
    edit('rtl/RasterIX/RasterIXCoreEF.v', [
        ('localparam STENCIL_WIDTH = 8,', 'localparam STENCIL_WIDTH = 32,'),
        ('NR_OF_COALESCED_BEATS_STENCIL = (8 * 16)', 'NR_OF_COALESCED_BEATS_STENCIL = (STENCIL_WIDTH * 16)'),
        ('.PIXEL_WIDTH(8)', '.PIXEL_WIDTH(STENCIL_WIDTH)'),
        ('    wire [7 : 0]                                     m_stencil_rdata_byte;\n', ''),
        ('    assign m_stencil_rdata = m_stencil_rdata_byte[0 +: STENCIL_WIDTH];\n', ''),
        ('.s_frag_rdata(m_stencil_rdata_byte)', '.s_frag_rdata(m_stencil_rdata)'),
        ('.s_frag_wstrb(|m_stencil_wstrb)', '.s_frag_wstrb({(STENCIL_WIDTH/8){|m_stencil_wstrb}})')])
    edit('rtl/RasterIX/RasterIXRenderCore.v', [
        ('localparam STENCIL_WIDTH = 8,', 'localparam STENCIL_WIDTH = 32,'),
        ('assign confStencilBufferClearStencil = confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_CLEAR_STENICL_POS +: RENDER_CONFIG_STENCIL_BUFFER_CLEAR_STENICL_SIZE - (RENDER_CONFIG_STENCIL_BUFFER_CLEAR_STENICL_SIZE - STENCIL_WIDTH)];',
         'assign confStencilBufferClearStencil = {1\'b0,confDepthBufferClearDepth[15:1],7\'d0,confFeatureEnable[14],confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_CLEAR_STENICL_POS +: 8]};'),
        ('assign confStencilBufferMask = zyboStencilWriteMask(confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_STENICL_MASK_POS +: 2]);', 'assign confStencilBufferMask = 32\'hffffffff; // low-byte masks already applied by fragment pipeline'),
        ('    PerFragmentPipeline perFragmentPipeline (', '''    PerFragmentPipeline perFragmentPipeline (
        .fogLutValid(cmd_fog_axis_tvalid && cmd_fog_axis_tready),
        .fogLutLast(cmd_xxx_axis_tlast), .fogLutData(cmd_xxx_axis_tdata[31:0]),
        .fogColor(confFragmentPipelineFogColor),''')])
    edit('rtl/RasterIX/PerFragmentPipeline.v', [
        ('module PerFragmentPipeline', 'module ZyboDsFragmentBase'),
        ('parameter STENCIL_WIDTH = 8,', 'parameter STENCIL_WIDTH = 32,'),
        ('clampDepth(s_frag_tdepth)', 's_frag_tdepth[15:0]'),
        ('wire [STENCIL_WIDTH - 1 : 0] step1_stencilRefValTmp = confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_REF_POS +: RENDER_CONFIG_STENCIL_BUFFER_REF_SIZE - (STENCIL_WIDTH - RENDER_CONFIG_STENCIL_BUFFER_REF_SIZE)];',
         'wire [STENCIL_WIDTH - 1 : 0] step1_stencilRefValTmp = {24\'d0,confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_REF_POS +: 8]};'),
        ('.refVal(confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_REF_POS +: RENDER_CONFIG_STENCIL_BUFFER_REF_SIZE - (STENCIL_WIDTH - RENDER_CONFIG_STENCIL_BUFFER_REF_SIZE)])',
         '.refVal({24\'d0,confStencilBufferConfig[RENDER_CONFIG_STENCIL_BUFFER_REF_POS +: 8]})'),
        ('.in(step1_destinationStencil), .out(zyboOldStencil)', '.in(step1_destinationStencil[7:0]), .out(zyboOldStencil)'),
        ('.in((step1_stencilTmp & zyboWriteMask) | (zyboOldStencil & ~zyboWriteMask))', '.in({24\'d0,(step1_stencilTmp[7:0] & zyboWriteMask) | (zyboOldStencil & ~zyboWriteMask)})'),
        ('    // STEP 2\n', '''    // Retain fog flag and the depth selected by depth-write semantics.
    wire [31:0] dsOldMetadata;
    wire [15:0] dsSourceFogDepth;
    wire [7:0] dsSourceAlpha;
    ValueDelay #(.VALUE_SIZE(56), .DELAY(3)) dsMetadataDelay (
        .clk(aclk), .ce(ce),
        .in({s_frag_tdestinationStencil,s_frag_tdepth[31:16],s_frag_tcolor[7:0]}),
        .out({dsOldMetadata,dsSourceFogDepth,dsSourceAlpha}));
    wire dsMetadataWrite=step1_writeFramebuffer &&
        (|conf[RENDER_CONFIG_FRAGMENT_COLOR_MASK_A_POS +: 4]) && !confFeatureEnable[13];
    wire dsFogFlag=confFeatureEnable[0] && ((dsSourceAlpha>=251) || dsOldMetadata[8]);
    wire [15:0] dsFogDepth=conf[RENDER_CONFIG_FRAGMENT_DEPTH_MASK_POS] ? dsSourceFogDepth:dsOldMetadata[31:16];
    wire [23:0] dsMetadata=dsMetadataWrite ? {dsFogDepth,7'd0,dsFogFlag}:dsOldMetadata[31:8];
    // STEP 2
'''),
        ('m_frag_stencil_tdata <= step1_stencil;', 'm_frag_stencil_tdata <= {dsMetadata,step1_stencil[7:0]};'),
        ('m_frag_stencil_tstrb <= step1_keep & step1_writeStencilBuffer;', 'm_frag_stencil_tstrb <= step1_keep & (step1_writeStencilBuffer | dsMetadataWrite);'),
    ])
    make_wrapper(dest)


def make_wrapper(dest):
    """Keep the upstream interface declaration authoritative instead of duplicating widths."""
    path=dest/'rtl/RasterIX/PerFragmentPipeline.v'
    base=path.read_text()
    header=base[base.index('module ZyboDsFragmentBase'):base.index('`include')]
    ports=re.findall(r'\b(input|output)\s+(?:wire|reg)\s*(\[[^\]]+\])?\s*(\w+)\s*[,\n]',header)
    assert len(ports)==29, f'Unexpected upstream fragment interface: {len(ports)}'
    out=[(width,name) for direction,width,name in ports if direction=='output' and name!='s_frag_tready']
    payload=[(width,name) for width,name in out if name not in ('m_frag_tvalid','m_frag_color_tdata')]
    widths=['('+width[1:-1].replace(':','-')+'+1)' if width else '1' for width,_ in payload]
    # Widths above retain expression text; explicit expression avoids tool-specific $bits.
    header=header.replace('module ZyboDsFragmentBase','module PerFragmentPipeline').replace('output reg','output wire')
    header=header.replace('    // Shader configurations', '''    input wire fogLutValid, fogLutLast,
    input wire [31:0] fogLutData, fogColor,
    // Shader configurations''')
    body='\n'.join(f'    wire {width} pre_{name};' for width,name in out)
    body+='\n    wire fogReady;\n    ZyboDsFragmentBase #(\n'
    params=('FRAMEBUFFER_INDEX_WIDTH','SCREEN_POS_WIDTH','DEPTH_WIDTH','STENCIL_WIDTH','SUB_PIXEL_WIDTH','SUB_PIXEL_CALC_PRECISION')
    body+=',\n'.join(f'        .{p}({p})' for p in params)+'\n    ) base (\n'
    connections=[]
    for direction,width,name in ports:
        expr='pre_'+name if direction=='output' and name!='s_frag_tready' else name
        if name=='m_frag_tready': expr='fogReady'
        if name=='confFeatureEnable': expr="confFeatureEnable[13] ? (confFeatureEnable & ~32'h1e):confFeatureEnable"
        if name=='s_frag_tcolor': expr='confFeatureEnable[13] ? s_frag_tdestinationColor:s_frag_tcolor'
        connections.append(f'        .{name}({expr})')
    body+=',\n'.join(connections)+'\n    );\n'
    body+='    ZyboDsFog #(.USER_WIDTH('+ '+'.join(widths)+'), .DIRECT_DEPTH(1), .FINAL_PASS(1)) finalFog (\n'
    body+='''        .aclk(aclk), .resetn(resetn),
        .s_fog_lut_axis_tvalid(fogLutValid), .s_fog_lut_axis_tready(),
        .s_fog_lut_axis_tlast(fogLutLast), .s_fog_lut_axis_tdata(fogLutData),
        .confFogColor(fogColor), .confEnable(confFeatureEnable[13] && pre_m_frag_stencil_tdata[8]),
        .confAlphaOnly(confFeatureEnable[11]), .confW(1'b0),
        .s_ready(fogReady), .s_valid(pre_m_frag_tvalid),
        .s_depth(32'd0), .s_depthZ({16'd0,pre_m_frag_stencil_tdata[31:16]}),
        .s_texelColor(pre_m_frag_color_tdata), .m_ready(m_frag_tready),
        .m_valid(m_frag_tvalid), .m_color(m_frag_color_tdata), .m_fogDepth(),
'''
    body+='        .s_user({'+','.join('pre_'+name for _,name in payload)+'}),\n'
    body+='        .m_user({'+','.join(name for _,name in payload)+'})\n    );\nendmodule\n'
    path.write_text(base+'\n'+header+body,newline='\n')
