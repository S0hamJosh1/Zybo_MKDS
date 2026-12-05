`timescale 1ns/1ps
// Same traffic for the original and candidate tag controller. All observations
// are made at its AXI address and cache-command handshakes.
module tb_texture_invalidate;
    reg clk=0, resetn=0, invalidate=0, valid=0, cmd_ready=1, arready=1;
    always #5 clk=~clk;
    reg [17:0] addr=0;
    wire ready, cmd_valid, cmd_load, arvalid;
    wire [17:0] cmd_addr, araddr;
    TextureCacheDirectMappedController #(.CACHE_SIZE(8192), .CACHE_LINE_SIZE(32),
        .ADDR_WIDTH(18), .DATA_WIDTH(64)) dut (
        .aclk(clk), .resetn(resetn), .enable(1'b1), .invalidate(invalidate),
        .s_tc_valid(valid), .s_tc_ready(ready), .s_tc_addr(addr),
        .m_tc_valid(cmd_valid), .m_tc_ready(cmd_ready), .m_tc_cmd(cmd_load),
        .m_tc_addr(cmd_addr), .m_axi_arvalid(arvalid), .m_axi_arready(arready),
        .m_axi_araddr(araddr));

    integer cycles=0, loads=0, reads=0, bursts=0, accepted=0;
    reg [17:0] expected;
    always @(posedge clk) begin
        cycles <= cycles+1;
        if (valid && ready) accepted <= accepted+1;
        if (cmd_valid && cmd_ready) begin
            if (cmd_addr !== expected) $fatal(1,"Wrong texel address");
            if (cmd_load) loads <= loads+1;
            else reads <= reads+1;
        end
        if (arvalid && arready) begin
            if (araddr !== (expected & 18'h3ffe0)) $fatal(1,"Wrong burst address");
            bursts <= bursts+1;
        end
        if (cycles > 6000) $fatal(1,"Timeout");
    end

    task fetch(input [17:0] a, input bit miss, input bit remap);
        integer l, r, b, n, start;
        begin
            @(negedge clk);
            l=loads; r=reads; b=bursts; n=accepted; start=cycles;
            expected=a; addr=a; valid=1; invalidate=remap;
            // Hold both outputs across the initial request and remap.
            cmd_ready=0; arready=0;
            do @(posedge clk); while (!ready);
            @(negedge clk); valid=0; invalidate=0;
            repeat(4) @(negedge clk);
            arready=1;
            repeat(3) @(negedge clk);
            cmd_ready=1;
            while (reads==r) @(negedge clk);
            repeat(2) @(negedge clk);
            if (accepted!=n+1 || loads!=l+miss || bursts!=b+miss || reads!=r+1)
                $fatal(1,"Wrong handshake counts at %h",a);
            if (remap) begin
                $display("remap-to-read with fixed stalls: %0d cycles", cycles-start);
                if (!$test$plusargs("BASELINE") && cycles-start>16)
                    $fatal(1,"Cache still scans tags after a remap");
            end
        end
    endtask
    initial begin
        repeat(3) @(negedge clk);
        resetn=1;
        wait(ready);
        fetch(18'h00012,1,0); fetch(18'h01ff2,1,0);
        fetch(18'h00012,0,0); fetch(18'h01ff2,0,0);
        fetch(18'h00012,1,1); fetch(18'h01ff2,1,0);
        fetch(18'h02012,1,0); fetch(18'h00012,1,0); // same index, different tag
        fetch(18'h00012,1,1);
        @(negedge clk); invalidate=1;
        repeat(4) @(negedge clk);
        invalidate=0;
        fetch(18'h00012,1,0); fetch(18'h00012,0,0);
        @(negedge clk); resetn=0;
        repeat(2) @(negedge clk); resetn=1;
        wait(ready);
        fetch(18'h00012,1,0);
        $display("PASS texture remap, misses, hits, conflicts, reset and stalls");
        $finish;
    end
endmodule
