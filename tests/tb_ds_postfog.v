`timescale 1ns/1ps
module tb_ds_postfog;
    reg clk=0; always #5 clk=~clk;
    reg resetn=0,ready=1,valid=0,lv=0,ll=0;
    reg [31:0] ld=0,conf=0,features=0,sc=0,src=0,z=0,old=0,dst=0;
    wire sr,ov,cw,sw;
    wire [31:0] color,metadata;
    PerFragmentPipeline dut(.aclk(clk),.resetn(resetn),.conf(conf),
        .confFeatureEnable(features),.confStencilBufferConfig(sc),
        .fogLutValid(lv),.fogLutLast(ll),.fogLutData(ld),.fogColor(32'h00ff00ff),
        .s_frag_tready(sr),.s_frag_tlast(1'b1),.s_frag_tkeep(1'b1),.s_frag_tvalid(valid),
        .s_frag_tcolor(src),.s_frag_tdepth(z),.s_frag_tindex(14'd37),
        .s_frag_tscreenPosX(16'd2),.s_frag_tscreenPosY(16'd3),
        .s_frag_tdestinationColor(dst),.s_frag_tdestinationDepth(16'd30000),
        .s_frag_tdestinationStencil(old),.m_frag_tready(ready),.m_frag_tvalid(ov),
        .m_frag_color_tdata(color),.m_frag_color_tstrb(cw),
        .m_frag_stencil_tstrb(sw),.m_frag_stencil_tdata(metadata));
    integer i,count,seen;
    reg [31:0] kept;
    reg burst=0;
    reg [31:0] expectedBurst[0:15];
    integer burstSeen=0;
    always @(posedge clk) if(burst && ov && ready) begin
        if(burstSeen>=16 || color!==expectedBurst[burstSeen])
            $fatal(1,"back-to-back fog stream corrupted at %0d: %h",burstSeen,color);
        burstSeen=burstSeen+1;
    end
    task send;
        input [31:0] wantMeta,wantColor;
        input wantWrite;
        begin
            while(!sr) @(negedge clk);
            valid=1; @(negedge clk); valid=0;
            ready=0; repeat(3) @(negedge clk); ready=1;
            seen=0;
            for(count=0;count<10;count=count+1) begin
                @(posedge clk); #1;
                if(ov) begin
                    seen=seen+1;
                    if(!cw || sw!==wantWrite || metadata!==wantMeta || color!==wantColor)
                        $fatal(1,"postfog meta=%h/%h color=%h/%h cw=%b sw=%b",metadata,wantMeta,color,wantColor,cw,sw);
                end
                @(negedge clk);
            end
            if(seen!=1) $fatal(1,"postfog lost/duplicate %0d",seen);
        end
    endtask
    initial begin
        repeat(5) @(negedge clk); resetn=1;
        for(i=0;i<64;i=i+1) begin
            lv=1; ll=i==63; ld=i%2==0 ? 127:0;
            @(negedge clk);
        end
        lv=0; ll=0;
        // Opaque fogged fragment replaces the previous fog flag and distance.
        features=32'h15; conf=2|(31<<14); sc=(2<<5)|(2<<13)|(1<<30);
        src=32'hff0000ff; dst=32'h0000ffff; old=32'h11110001; z=32'h22221000;
        send(32'h22220102,32'hff0000ff,1);
        // Translucent: preserve fog distance when depth writes are disabled.
        conf=2|(30<<14); src=32'hff00007b; old=32'h11110101;
        send(32'h11110102,32'hff00007b,1);
        old=32'h11110001; send(32'h11110002,32'hff00007b,1); // AND old fog flag
        old=32'h11110101; features=32'h14;
        send(32'h11110002,32'hff00007b,1); // AND source fog flag
        features=32'h15; conf=2|(31<<14);
        send(32'h22220102,32'hff00007b,1); // translucent depth update
        // Final pass fetches destination color even if its alpha is zero, fogs
        // using retained metadata, and never updates stencil/depth metadata.
        features=32'h2012; conf=2|(30<<14); sc=3<<30;
        old=32'h22220102; dst=32'hff000000; src=32'hffffffff;
        send(old,32'h00ff00ff,0);
        old=32'h22220002; send(old,dst,0);
        for(i=0;i<16;i=i+1) expectedBurst[i]=i%2 ? 32'h00ff00ff:(32'h100000ff+(i<<24));
        burst=1;
        for(i=0;i<16;i=i+1) begin
            if(!sr) $fatal(1,"final fog cannot sustain one Z pixel per clock");
            valid=1; old=32'h22220002|((i%2)<<8); dst=32'h100000ff+(i<<24);
            @(negedge clk);
        end
        valid=0; repeat(10) @(negedge clk); burst=0;
        if(burstSeen!=16) $fatal(1,"back-to-back stream lost fragments: %0d",burstSeen);
        $display("PASS DS final fog: retained depth, fog flag AND, final color fetch, masks, stalls");
        $finish;
    end
endmodule
