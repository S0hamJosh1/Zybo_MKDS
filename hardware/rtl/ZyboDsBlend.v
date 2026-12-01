// SPDX-License-Identifier: GPL-3.0-or-later
// DS RGB blend and max-alpha accumulation. Same three CE cycles as ColorBlender.
// This module is for the project's RGBA8888 offscreen ABI, not generic OpenGL.
module ZyboDsBlend #(
    parameter SUB_PIXEL_WIDTH = 8,
    parameter SUB_PIXEL_CALC_PRECISION = 8
)(
    input wire aclk, resetn, ce,
    input wire [3:0] funcSFactor, funcDFactor,
    input wire confEnable,
    input wire [31:0] sourceColor, destColor,
    output wire [31:0] color
);
    // Constant table for round(alpha * 31 / 255). All divisions are elaboration-time.
    wire [4:0] alphaTable [0:255];
    genvar alpha;
    generate for (alpha=0; alpha<256; alpha=alpha+1) begin : alpha_entry
        assign alphaTable[alpha] = (alpha*31 + 127) / 255;
    end endgenerate

    wire [4:0] quantizedAlpha = alphaTable[sourceColor[7:0]];
    wire blend = confEnable && destColor[7:0] != 0 && quantizedAlpha != 31;
    reg [5:0] sourceWeight, destWeight;
    reg [23:0] sourceRgb, destRgb;
    reg [7:0] selectedAlpha, productAlpha, outputAlpha;
    always @(posedge aclk) if (ce) begin
        sourceRgb <= sourceColor[31:8];
        destRgb <= destColor[31:8];
        sourceWeight <= blend ? {1'b0,quantizedAlpha} + 6'd1 : 6'd32;
        destWeight <= blend ? {1'b0,~quantizedAlpha} : 6'd0;
        selectedAlpha <= blend && destColor[7:0] > sourceColor[7:0] ?
                         destColor[7:0] : sourceColor[7:0];
        productAlpha <= selectedAlpha;
        outputAlpha <= productAlpha;
    end
    assign color[7:0] = outputAlpha;

    genvar channel;
    generate for (channel=0; channel<3; channel=channel+1) begin : rgb_channel
        reg [12:0] sourceProduct, destProduct;
        wire [12:0] sum = sourceProduct + destProduct;
        reg [7:0] outputChannel;
        always @(posedge aclk) if (ce) begin
            sourceProduct <= sourceRgb[channel*8 +: 8] * sourceWeight;
            destProduct <= destRgb[channel*8 +: 8] * destWeight;
            outputChannel <= sum[12:5];
        end
        assign color[8+channel*8 +: 8] = outputChannel;
    end endgenerate
endmodule
