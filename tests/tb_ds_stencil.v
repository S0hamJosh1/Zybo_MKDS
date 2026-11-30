`timescale 1ns/1ps
module tb_ds_stencil;
    reg clk=0; always #5 clk=~clk;
    reg ready=1, valid=0, resetn=0;
    reg [31:0] conf=0, stencilConf=0, src=32'hff0000ff, depth=100;
    reg [31:0] dstStencil=0;
    wire outValid, colorWrite, stencilWrite;
    wire [31:0] stencil;
    PerFragmentPipeline dut(.aclk(clk),.resetn(resetn),.conf(conf),
        .fogLutValid(1'b0),.fogLutLast(1'b0),.fogLutData(32'd0),.fogColor(32'd0),
        .confFeatureEnable(32'h1c),.confStencilBufferConfig(stencilConf),
        .s_frag_tlast(1'b0),.s_frag_tkeep(1'b1),.s_frag_tvalid(valid),
        .s_frag_tcolor(src),.s_frag_tdepth(depth),.s_frag_tindex(14'd0),
        .s_frag_tscreenPosX(16'd0),.s_frag_tscreenPosY(16'd0),
        .s_frag_tdestinationColor(32'hffffffff),.s_frag_tdestinationDepth(16'd200),
        .s_frag_tdestinationStencil(dstStencil),.m_frag_tready(ready),
        .m_frag_tvalid(outValid),.m_frag_color_tstrb(colorWrite),
        .m_frag_stencil_tstrb(stencilWrite),.m_frag_stencil_tdata(stencil));
    integer seen=0,i;
    reg [7:0] expectedStencil;
    reg expectedColor, expectedWrite;
    task run;
        input [31:0] sc; input [31:0] z; input [7:0] a, old, expected;
        input cw, sw;
        begin
            @(negedge clk); stencilConf=sc; depth=z; src[7:0]=a; dstStencil=old;
            expectedStencil=expected; expectedColor=cw; expectedWrite=sw;
            valid=1; seen=0;
            @(negedge clk); valid=0;
            // Stall with the fragment inside the pipeline, then resume.
            ready=0; repeat(2) @(negedge clk); ready=1;
            for(i=0;i<8;i=i+1) begin
                @(posedge clk); #1;
                if(outValid) begin
                    seen=seen+1;
                    if(colorWrite!==expectedColor || stencilWrite!==expectedWrite)
                        $fatal(1,"write gates got color=%b stencil=%b",colorWrite,stencilWrite);
                    if(stencilWrite && stencil!==expectedStencil)
                        $fatal(1,"stencil got %h expected %h",stencil,expectedStencil);
                end
                @(negedge clk);
            end
            if(seen!=1) $fatal(1,"lost/duplicated fragment: %d",seen);
        end
    endtask
    initial begin
        // depth LESS, alpha GREATER 0; full color/depth write masks.
        conf=2 | (5<<3) | (31<<14);
        repeat(5) @(negedge clk);
        resetn=1;
        // Packed DS register: func:3, test-mask:2, ref:8, ops:9, clear:8, write-mask:2.
        run((47<<5)|(2<<13)|(1<<30),100,255,0,47,1,1);
        run(6|(1<<3)|(111<<5)|(2<<13)|(1<<30),100,123,111,111,0,1);
        run((128<<5)|(2<<16)|(2<<30),300,255,47,175,0,1);
        run(3|(3<<3)|(128<<5)|(1<<13)|(2<<30),100,123,175,47,1,1);
        run((47<<5)|(2<<13)|(1<<30),100,0,11,11,0,0);
        $display("PASS DS stencil: IDs, shadow mask, masked writes, alpha rejection, stalls"); $finish;
    end
endmodule
