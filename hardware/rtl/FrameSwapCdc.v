// SPDX-License-Identifier: MIT
// Bundled-data handshake. Payload remains stable until acknowledgement returns.
// Both domains must be reset together; destination reset releases synchronously.
module FrameSwapCdc(
    input wire src_clk, src_resetn, src_swap, src_vsync,
    input wire [31:0] src_address, output reg src_swapped,
    input wire dst_clk, dst_resetn, dst_swapped,
    output reg dst_swap, dst_vsync, output reg [31:0] dst_address
);
    reg request, acknowledge, busy;
    reg [32:0] payload;
    (* ASYNC_REG = "TRUE" *) reg req_meta, req_sync;
    (* ASYNC_REG = "TRUE" *) reg ack_meta, ack_sync;
    always @(posedge src_clk) begin
        if (!src_resetn) begin
            request <= 0; busy <= 0; payload <= 0;
            ack_meta <= 0; ack_sync <= 0; src_swapped <= 1;
        end else begin
            ack_meta <= acknowledge; ack_sync <= ack_meta;
            if (!busy && src_swap && src_swapped) begin
                payload <= {src_vsync, src_address};
                request <= ~request; busy <= 1;
            end
            if (busy && ack_sync == request) begin
                src_swapped <= 0;
                if (!src_swap) begin busy <= 0; src_swapped <= 1; end
            end
        end
    end
    always @(posedge dst_clk) begin
        if (!dst_resetn) begin
            req_meta <= 0; req_sync <= 0; acknowledge <= 0;
            dst_swap <= 0; dst_vsync <= 0; dst_address <= 0;
        end else begin
            req_meta <= request; req_sync <= req_meta;
            if (!dst_swap && req_sync != acknowledge && dst_swapped) begin
                {dst_vsync, dst_address} <= payload;
                dst_swap <= 1;
            end
            if (dst_swap && !dst_swapped) begin
                dst_swap <= 0; acknowledge <= req_sync;
            end
        end
    end
endmodule
