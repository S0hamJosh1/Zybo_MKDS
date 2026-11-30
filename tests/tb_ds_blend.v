`timescale 1ns/1ps
module tb_ds_blend;
    reg clk=0; always #5 clk=~clk;
    reg ce=1, enable=1;
    reg [31:0] src=0, dst=0;
    wire [31:0] result;
    ZyboDsBlend dut(.aclk(clk),.resetn(1'b1),.ce(ce),.funcSFactor(4'd6),
        .funcDFactor(4'd7),.confEnable(enable),.sourceColor(src),.destColor(dst),.color(result));
    reg [31:0] q0=0,q1=0,q2=0, expected;
    integer a,d,k,n,cycles=0;
    function [31:0] reference;
        input [31:0] s,t; input en;
        integer j,w,x;
        begin
            reference=s; w=(s[7:0]*31+127)/255+1;
            if(en && w<32 && t[7:0]!=0) begin
                for(j=1;j<4;j=j+1) begin
                    x=(s[j*8+:8]*w + t[j*8+:8]*(32-w))/32;
                    reference[j*8+:8]=x;
                end
                reference[7:0]=s[7:0]>t[7:0] ? s[7:0]:t[7:0];
            end
        end
    endfunction
    task tick;
        begin
            @(posedge clk);
            if(ce) begin q2=q1; q1=q0; q0=reference(src,dst,enable); cycles=cycles+1; end
            #1;
            if(cycles>=3 && result!==q2) $fatal(1,"blend got %h expected %h",result,q2);
            @(negedge clk);
        end
    endtask
    initial begin
        @(negedge clk);
        for(a=0;a<32;a=a+1) for(d=0;d<32;d=d+1) for(k=0;k<4;k=k+1) begin
            src={$random}; dst={$random};
            src[7:0]=(a<<3)|(a>>2); dst[7:0]=(d<<3)|(d>>2);
            enable=k!=0; ce=1; tick;
            ce=0; tick; // backpressure must hold all pipeline stages
        end
        ce=1; tick; tick; tick;
        $display("PASS DS blend: all alpha pairs, RGB, disable and CE stalls"); $finish;
    end
endmodule
