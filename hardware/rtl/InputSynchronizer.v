// SPDX-License-Identifier: MIT
module InputSynchronizer(input wire clk, input wire resetn,
    input wire [11:0] raw, (* ASYNC_REG = "TRUE" *) output reg [11:0] synced);
    (* ASYNC_REG = "TRUE" *) reg [11:0] stage1;
    always @(posedge clk) begin
        if (!resetn) begin stage1 <= 12'h0ff; synced <= 12'h0ff; end
        else begin stage1 <= raw; synced <= stage1; end
    end
endmodule
