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
    reg [31:0] stage0, stage1, stage2;
    integer i;
    reg [5:0] weight;
    reg [5:0] inverseWeight;
    reg [12:0] scaledAlpha;
    reg [13:0] quotient;
    reg [13:0] sum;
    always @(posedge aclk) if (ce) begin
        stage0 = sourceColor;
        scaledAlpha = {5'b0,sourceColor[7:0]}*13'd31 + 13'd127;
        // Exact division by 255 for this bounded range, using shifts/adds.
        quotient = ({1'b0,scaledAlpha}+14'd1+{9'b0,scaledAlpha[12:8]}) >> 8;
        weight = quotient[5:0] + 6'd1;
        inverseWeight = 6'd32-weight;
        if (confEnable && weight != 32 && destColor[7:0] != 0) begin
            for (i=1;i<4;i=i+1) begin
                sum = sourceColor[i*8 +: 8]*weight + destColor[i*8 +: 8]*inverseWeight;
                stage0[i*8 +: 8] = sum[12:5];
            end
            stage0[7:0] = sourceColor[7:0] > destColor[7:0] ? sourceColor[7:0] : destColor[7:0];
        end
        stage1 <= stage0;
    end
    // stage1 is the first registered result; preserve the upstream 3-cycle latency.
    reg [31:0] delayed;
    always @(posedge aclk) if (ce) begin delayed <= stage1; stage2 <= delayed; end
    assign color = stage2;
endmodule
