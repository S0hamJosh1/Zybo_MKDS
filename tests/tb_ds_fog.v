`timescale 1ns/1ps
module tb_ds_fog;
    reg clk=0; always #5 clk=~clk;
    reg resetn=0,lv=0,ll=0,en=1,alphaOnly=0,wMode=0,valid=0,ready=0;
    reg [31:0] ld=0,fc=32'h0000ffff,zw=0,zz=0,src=32'hff0000ff;
    reg [15:0] user=0;
    wire lr,sready,mvalid;
    wire [31:0] color;
    wire [15:0] outUser,fogDepth;
    ZyboDsFog #(.USER_WIDTH(16)) dut(clk,resetn,lv,lr,ll,ld,fc,en,alphaOnly,wMode,
        sready,valid,user,zw,zz,src,ready,mvalid,outUser,color,fogDepth);
    integer i,sh,off,depth,step,idx,frac,den,d,expn,j,cycles;
    reg [63:0] wide;
    reg [31:0] expected,held;
    task upload;
        input integer shift,offset,full;
        begin
            for(i=0;i<64;i=i+1) begin
                lv=1; ll=(i==63);
                ld=(i%2==0) ? (full ? 127:(i/2)*4) : ((shift<<16)|offset);
                @(negedge clk); lv=0; ll=0;
                if(i%3==0) @(negedge clk);
            end
        end
    endtask
    task check;
        input [31:0] want;
        begin
            while(!sready) @(negedge clk);
            user=user+1; valid=1;
            @(negedge clk); valid=0;
            cycles=0;
            while(!mvalid && cycles<45) begin @(negedge clk); cycles=cycles+1; end
            if(!mvalid || color!==want || outUser!==user)
                $fatal(1,"fog z=%h w=%h got=%h want=%h valid=%b user=%h/%h",zz,zw,color,want,mvalid,outUser,user);
            held=color;
            repeat(3) begin
                @(negedge clk);
                if(!mvalid || color!==held || sready) $fatal(1,"output changed under backpressure");
            end
            ready=1; @(negedge clk); ready=0;
        end
    endtask
    function [31:0] expectedColor;
        input integer dep,shift,offset;
        integer delta,lg,idx,nxt,frac,step,d;
        begin
            lg=shift<10 ? 10-shift:0; step=1<<lg;
            delta=dep>offset+step ? dep-offset-step:0;
            idx=delta/step; if(idx>31) idx=31;
            nxt=idx==31 ? 31:idx+1; frac=idx==31 ? 0:delta%step;
            if(shift>10) begin idx=dep>offset ? 31:0; nxt=idx; frac=0; end
            d=(idx*4*(step-frac)+nxt*4*frac)/step;
            expectedColor=(((255*(128-d))>>7)<<24)|(((255*d)>>7)<<8)|255;
        end
    endfunction
    initial begin
        repeat(2) @(negedge clk); resetn=1;
        for(sh=0;sh<16;sh=sh+1) begin
            off=123; upload(sh,off,0);
            for(j=0;j<70;j=j+1) begin
                depth=j<4 ? off+j-2 : j*513;
                if(depth>32767) depth=32767;
                zz=depth*2;
                check(expectedColor(depth,sh,off));
            end
        end
        // Exact integer reciprocal over exponent extremes and non-power-of-two W.
        upload(0,0,0); wMode=1;
        for(expn=110;expn<156;expn=expn+1) for(j=0;j<3;j=j+1) begin
            zw=(expn<<23)|(j*23'h234567);
            if(expn<114) depth=65535;
            else if(expn>153) depth=0;
            else begin
                wide=(64'd1<<(153-expn))/(24'h800000|(zw&23'h7fffff));
                depth=wide>65535 ? 65535:wide;
            end
            check(expectedColor(depth,0,0));
        end
        upload(0,0,1); wMode=0; alphaOnly=1; fc=0; zz=100;
        check(32'hff000000); // RGB survives fogged alpha zero
        alphaOnly=0; check(0);
        en=0; check(src);
        $display("PASS DS fog: all shifts, table edges, Z/W, reciprocal, alpha-only, enable, stalls");
        $finish;
    end
endmodule
