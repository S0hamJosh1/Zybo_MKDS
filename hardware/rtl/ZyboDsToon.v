// GPL-3.0-or-later. DS toon table at the existing TMU boundaries.
// Command words 2*i: [22:8] RGB555, [6:0] fog density. Odd words are fog config.
// The TMU carries the original primary color in its user payload for highlight.
module ZyboDsToon (
    input wire aclk, resetn, lutValid, lutLast,
    input wire [31:0] lutData,
    input wire enable, highlight,
    input wire [31:0] primary, delayedPrimary, textured,
    output wire [31:0] shadedPrimary, shadedColor
);
    reg [14:0] toon[0:31];
    reg [5:0] cursor;
    always @(posedge aclk) begin
        if (!resetn) cursor <= 0;
        else if (lutValid) begin
            if (!cursor[0]) toon[cursor[5:1]] <= lutData[22:8];
            cursor <= lutLast ? 0 : cursor+1'b1;
        end
    end
    function [4:0] index;
        input [7:0] red;
        reg [12:0] scaled;
        reg [13:0] quotient;
        begin
            scaled=red*13'd31+13'd127;
            quotient=({1'b0,scaled}+14'd1+({1'b0,scaled}>>8))>>8;
            index=quotient[4:0];
        end
    endfunction
    function [23:0] expand;
        input [14:0] c;
        begin expand={c[4:0],c[4:2],c[9:5],c[9:7],c[14:10],c[14:12]}; end
    endfunction
    function [7:0] addSat;
        input [7:0] a,b;
        reg [8:0] sum;
        begin sum={1'b0,a}+{1'b0,b}; addSat=sum[8] ? 8'hff : sum[7:0]; end
    endfunction
    wire [4:0] currentIndex=index(primary[31:24]);
    wire [4:0] delayedIndex=index(delayedPrimary[31:24]);
    wire [23:0] color=expand(toon[currentIndex]);
    wire [23:0] added=expand(toon[delayedIndex]);
    assign shadedPrimary=!enable ? primary :
        {highlight ? {3{primary[31:24]}} : color, primary[7:0]};
    assign shadedColor=!(enable && highlight) ? textured :
        {addSat(textured[31:24],added[23:16]),addSat(textured[23:16],added[15:8]),
         addSat(textured[15:8],added[7:0]),textured[7:0]};
endmodule
