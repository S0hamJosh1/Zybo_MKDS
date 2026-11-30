// GPL-3.0-or-later. Project fog stage, replacing RasterIX's exponential GL LUT.
// Z fog accepts one pixel/clock. W fog uses a bounded 40-cycle integer reciprocal
// to avoid a large combinational divider on XC7Z010. All streams honor stalls.
module ZyboDsFog #(
    parameter USER_WIDTH=1, SUB_PIXEL_WIDTH=8, SUB_PIXEL_CALC_PRECISION=8,
    parameter DEPTH_ONLY=0, DIRECT_DEPTH=0
) (
    input wire aclk, resetn,
    input wire s_fog_lut_axis_tvalid,
    output wire s_fog_lut_axis_tready,
    input wire s_fog_lut_axis_tlast,
    input wire [31:0] s_fog_lut_axis_tdata,
    input wire [31:0] confFogColor,
    input wire confEnable, confAlphaOnly, confW,
    output wire s_ready,
    input wire s_valid,
    input wire [USER_WIDTH-1:0] s_user,
    input wire [31:0] s_depth, s_depthZ, s_texelColor,
    input wire m_ready,
    output reg m_valid,
    output reg [USER_WIDTH-1:0] m_user,
    output reg [31:0] m_color,
    output reg [15:0] m_fogDepth
);
    reg [6:0] density[0:31];
    reg [5:0] cursor;
    reg [14:0] offset;
    reg [3:0] shift;
    assign s_fog_lut_axis_tready=1;
    always @(posedge aclk) begin
        if(!resetn) begin cursor<=0; offset<=0; shift<=0; end
        else if(s_fog_lut_axis_tvalid) begin
            if(!cursor[0]) density[cursor[5:1]]<=s_fog_lut_axis_tdata[6:0];
            if(cursor==1) begin
                offset<=s_fog_lut_axis_tdata[14:0]; shift<=s_fog_lut_axis_tdata[19:16];
            end
            cursor<=s_fog_lut_axis_tlast ? 0:cursor+1'b1;
        end
    end
    function [31:0] fog;
        input [15:0] depth;
        input [31:0] color, fc;
        input enabled, alphaOnly;
        reg [15:0] delta;
        reg [15:0] first;
        reg [3:0] lg;
        reg [15:0] tableIndex;
        reg [4:0] idx, next;
        reg [10:0] step, frac;
        reg [18:0] weighted;
        reg [18:0] shifted;
        reg [10:0] inverseFrac;
        reg [7:0] inverseDensity;
        reg [7:0] d;
        reg [15:0] blended;
        integer ch;
        begin
            fog=color;
            lg=shift<10 ? 4'd10-shift:4'd0;
            step=11'd1<<lg;
            first={1'b0,offset}+{5'd0,step};
            delta=depth>first ? depth-first:16'd0;
            tableIndex=delta>>lg;
            idx=tableIndex>31 ? 5'd31:tableIndex[4:0];
            next=idx==31 ? 5'd31:idx+1'b1;
            frac=idx==31 ? 11'd0:(delta[10:0] & (step-1'b1));
            if(shift>10) begin idx=depth>{1'b0,offset} ? 31:0; next=idx; frac=0; end
            inverseFrac=step-frac;
            weighted=density[idx]*inverseFrac+density[next]*frac;
            shifted=weighted>>lg; d=shifted[7:0];
            if(d==127) d=128;
            inverseDensity=8'd128-d;
            for(ch=0;ch<4;ch=ch+1) begin
                blended=color[ch*8+:8]*inverseDensity+fc[ch*8+:8]*d;
                if(enabled && (!alphaOnly || ch==0)) fog[ch*8+:8]=blended[14:7];
            end
        end
    endfunction
    reg busy;
    reg [5:0] remaining;
    reg [39:0] quotient;
    reg [24:0] remainder;
    reg [23:0] denominator;
    reg [31:0] heldColor, heldFog;
    reg heldAlphaOnly;
    wire [24:0] trial={remainder[23:0],quotient[39]};
    wire subtract=trial>={1'b0,denominator};
    wire [39:0] nextQuotient={quotient[38:0],subtract};
    wire [24:0] nextRemainder=subtract ? trial-{1'b0,denominator}:trial;
    wire [15:0] wDepth=|nextQuotient[39:16] ? 16'hffff:nextQuotient[15:0];
    wire [15:0] zDepth=DIRECT_DEPTH ? s_depthZ[15:0] :
        s_depthZ[31] ? 16'd0 : |s_depthZ[30:16] ? 16'h7fff : {1'b0,s_depthZ[15:1]};
    // IEEE inverseW = mantissa * 2^(exponent-150); W*8 = 2^(153-exponent)/mantissa.
    wire [7:0] exponent=s_depth[30:23];
    assign s_ready=!busy && (!m_valid || m_ready);
    always @(posedge aclk) begin
        if(!resetn) begin busy<=0; m_valid<=0; remaining<=0; m_color<=0; m_user<=0; m_fogDepth<=0; end
        else begin
            if(m_valid && m_ready) m_valid<=0;
            if(s_valid && s_ready) begin
                m_user<=s_user;
                if(confEnable && confW && exponent>=114 && exponent<=153 && !s_depth[31]) begin
                    busy<=1; remaining<=40; quotient<=40'd1<<(153-exponent);
                    remainder<=0; denominator<={1'b1,s_depth[22:0]};
                    heldColor<=s_texelColor; heldFog<=confFogColor; heldAlphaOnly<=confAlphaOnly;
                end else begin
                    m_fogDepth<=confW ? (exponent<114 ? 16'hffff:16'd0):zDepth;
                    m_color<=DEPTH_ONLY ? s_texelColor : fog(confW ? (exponent<114 ? 16'hffff:16'd0):zDepth,
                                 s_texelColor,confFogColor,confEnable,confAlphaOnly);
                    m_valid<=1;
                end
            end
            if(busy) begin
                quotient<=nextQuotient; remainder<=nextRemainder; remaining<=remaining-1'b1;
                if(remaining==1) begin
                    busy<=0; m_valid<=1;
                    m_fogDepth<=wDepth;
                    m_color<=DEPTH_ONLY ? heldColor : fog(wDepth,heldColor,heldFog,1'b1,heldAlphaOnly);
                end
            end
        end
    end
endmodule
