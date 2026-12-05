`timescale 1ns/1ps
// Exercise the actual RenderCore -> cache -> MMU -> AXI path. Force only the
// rasterizer's request/configuration signals so no triangle setup is needed.
module texture_fetch_probe #(parameter FILTERING=0)(output reg done=0);
    `include "RegisterAndDescriptorDefines.vh"
    reg clk=0;
    always #5 clk=~clk;
    reg resetn=0;
    wire arvalid, rready;
    wire [31:0] araddr;
    wire [7:0] arlen;
    reg arready=0, rvalid=0, rlast=0;
    reg [31:0] page;
    reg [15:0] memory_texel;
    integer reads=0, texels=0;
    reg [15:0] observed=0;
    RasterIXRenderCore #(
        .TMU_COUNT(1), .ENABLE_TEXTURE_CACHE(1), .TEXTURE_CACHE_SIZE(8192),
        .ENABLE_TEXTURE_FILTERING(FILTERING), .ENABLE_MIPMAPPING(0),
        .ENABLE_RASTERIZER_FLOAT_INTERPOLATION(0), .RASTERIZER_FIXPOINT_PRECISION(18)
    ) dut (
        .aclk(clk), .resetn(resetn),
        .s_cmd_axis_tvalid(1'b0), .s_cmd_axis_tlast(1'b0), .s_cmd_axis_tdata(32'b0),
        .m_tmu0_axi_arvalid(arvalid), .m_tmu0_axi_araddr(araddr),
        .m_tmu0_axi_arlen(arlen), .m_tmu0_axi_arready(arready),
        .m_tmu0_axi_rid(8'b0), .m_tmu0_axi_rdata({4{memory_texel}}),
        .m_tmu0_axi_rresp(2'b0), .m_tmu0_axi_rlast(rlast),
        .m_tmu0_axi_rvalid(rvalid), .m_tmu0_axi_rready(rready)
    );
    always @(posedge clk) begin
        if(resetn && arvalid && arready) reads <= reads+1;
        if(resetn && dut.tr0_texel_valid) begin
            texels <= texels+1;
            observed <= dut.tr0_texel_00;
        end
    end
    integer beat, mapping;
    initial begin
        force dut.confFeatureEnable = 1 << RENDER_CONFIG_FEATURE_ENABLE_TMU0_POS;
        force dut.confTMU0TexEnvConfig = SRC_TEXTURE << RENDER_CONFIG_TMU_TEX_ENV_SRC_REG_RGB0_POS;
        force dut.confTMU0TextureConfig = 0;
        force dut.cmd_tmu0_axis_tvalid = 1'b0;
        force dut.cmd_xxx_axis_tlast = 1'b1;
        force dut.cmd_xxx_axis_tdata = page;
        force dut.tr0_valid = 1'b0;
        force dut.tr0_addr_00 = 17'd9;
        force dut.tr0_addr_01 = 17'd9;
        force dut.tr0_addr_10 = 17'd9;
        force dut.tr0_addr_11 = 17'd9;
        force dut.tr0_texel_ready = 1'b1;
        repeat(4) @(negedge clk);
        resetn=1;
        // Rebind the same virtual texel to a second DDR page with a different
        // color. It must miss again, including with nearest filtering.
        for (mapping=0; mapping<2; mapping=mapping+1) begin
            page = mapping==0 ? 32'h0e000800 : 32'h0e001000;
            memory_texel = mapping==0 ? 16'hf801 : 16'h07c1;
            force dut.cmd_tmu0_axis_tvalid=1'b1;
            @(negedge clk);
            force dut.cmd_tmu0_axis_tvalid=1'b0;
            repeat(300) @(negedge clk);
            force dut.tr0_valid=1'b1;
            do @(posedge clk); while(!dut.tr0_ready);
            @(negedge clk);
            force dut.tr0_valid=1'b0;
            wait(arvalid);
            if(araddr !== page || arlen !== 8'd3)
                $fatal(1,"Bad texture AXI request: filtering=%0d address=%h len=%0d",FILTERING,araddr,arlen);
            @(negedge clk);
            arready=1;
            @(negedge clk);
            arready=0;
            rvalid=1;
            for(beat=0;beat<4;beat=beat+1) begin
                rlast=(beat==3);
                do @(posedge clk); while(!rready);
                @(negedge clk);
            end
            rvalid=0; rlast=0;
            wait(texels==mapping+1);
            if(observed !== memory_texel || reads!=mapping+1)
                $fatal(1,"Bad fetched texel: filtering=%0d value=%h reads=%0d",FILTERING,observed,reads);
            @(negedge clk);
        end
        $display("PASS texture fetch filtering=%0d: both mappings returned their DDR texels",FILTERING);
        done=1;
    end
    initial begin
        repeat(3000) @(posedge clk);
        if(!done) $fatal(1,"Texture fetch stalled: filtering=%0d reads=%0d texels=%0d value=%h",FILTERING,reads,texels,observed);
    end
endmodule

module tb_texture_fetch;
    wire nearest_done, filtering_done;
    texture_fetch_probe #(.FILTERING(0)) nearest_probe(nearest_done);
    texture_fetch_probe #(.FILTERING(1)) filtering_probe(filtering_done);
    initial begin
        wait(nearest_done && filtering_done);
        $display("PASS nearest and filtering-capable texture fetch regression");
        $finish;
    end
endmodule
