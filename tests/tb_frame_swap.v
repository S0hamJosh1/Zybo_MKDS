`timescale 1ns/1ps
module tb_frame_swap;
    reg src_clk=0, dst_clk=0, src_resetn=0, dst_resetn=0;
    always #5 src_clk=~src_clk;
    always #19 dst_clk=~dst_clk;
    reg src_swap=0, src_vsync=0, dst_swapped=1;
    reg [31:0] src_address=0;
    wire src_swapped, dst_swap, dst_vsync;
    wire [31:0] dst_address;
    integer accepted=0;
    FrameSwapCdc dut(.*);
    task transfer(input [31:0] address, input vsync);
        begin
            @(negedge src_clk);
            src_address=address; src_vsync=vsync; src_swap=1;
            wait(dst_swap);
            @(negedge dst_clk);
            if(dst_address !== address || dst_vsync !== vsync) $fatal(1,"Corrupted CDC payload");
            // Destination may wait several pixel cycles for a frame boundary.
            repeat(7) begin
                @(negedge dst_clk);
                if(!dst_swap || dst_address !== address) $fatal(1,"Request changed before acceptance");
            end
            dst_swapped=0; accepted=accepted+1;
            wait(!dst_swap);
            @(negedge dst_clk); dst_swapped=1;
            wait(!src_swapped);
            @(negedge src_clk); src_swap=0;
            wait(src_swapped);
            repeat(4) @(negedge src_clk);
            if(dst_swap) $fatal(1,"Duplicate request");
        end
    endtask
    initial begin
        #100; src_resetn=1; dst_resetn=1;
        transfer(32'h0f200000,1);
        transfer(32'h0f400000,0);
        transfer(32'h0fe00000,1);
        if(accepted != 3) $fatal(1,"Missing transfer");
        $display("PASS: three frame swaps across asynchronous clocks, held payload, delayed acknowledgement");
        $finish;
    end
    initial begin #20000; $fatal(1,"CDC timeout"); end
endmodule
