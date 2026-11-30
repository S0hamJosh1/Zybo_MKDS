`timescale 1ns/1ps
module tb_ds_toon;
    reg clk=0; always #5 clk=~clk;
    reg resetn=0,valid=0,last=0,en=0,hi=0;
    reg [31:0] data=0,primary=0,delayed=0,textured=0;
    wire [31:0] shaded,color;
    ZyboDsToon dut(clk,resetn,valid,last,data,en,hi,primary,delayed,textured,shaded,color);
    integer i,r,idx,red,green,blue,sat;
    reg [31:0] expected;
    initial begin
        repeat(2) @(negedge clk); resetn=1;
        for(i=0;i<64;i=i+1) begin
            // Every table entry differs. Odd words must not change toon data.
            valid=1; last=(i==63);
            data=(i%2==0) ? (((i/2)|((31-i/2)<<5)|((i/2)<<10))<<8) : 32'hffffffff;
            @(negedge clk); valid=0; last=0;
            @(negedge clk); // stream bubble
        end
        en=1;
        for(r=0;r<256;r=r+1) begin
            idx=(r*31+127)/255;
            red=(idx<<3)|(idx>>2); green=((31-idx)<<3)|((31-idx)>>2);
            primary=(r<<24)|32'h00123456; delayed=primary; textured=32'h4080c056;
            hi=0; #1;
            expected=(red<<24)|(green<<16)|(red<<8)|8'h56;
            if(shaded!==expected || color!==textured) $fatal(1,"toon index %0d: %h expected %h",r,shaded,expected);
            hi=1; #1;
            if(shaded!==((r<<24)|(r<<16)|(r<<8)|8'h56)) $fatal(1,"highlight primary");
            red=red+64; if(red>255) red=255;
            green=green+128; if(green>255) green=255;
            blue=((idx<<3)|(idx>>2))+192; if(blue>255) blue=255;
            expected=(red<<24)|(green<<16)|(blue<<8)|8'h56;
            if(color!==expected) $fatal(1,"highlight %0d: %h expected %h",r,color,expected);
        end
        en=0; #1;
        if(shaded!==primary || color!==textured) $fatal(1,"disabled mode");
        $display("PASS DS toon: all 256 interpolated red values, highlight saturation, stream bubbles");
        $finish;
    end
endmodule
