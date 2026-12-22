`timescale 1ns/1ps

module TB_CGLA_Local_Data_Memory;
    parameter CLK_PERIOD = 10;
    reg CLK;
    reg pe_we, pe_re, ext_we, ext_re;
    reg [9:0] pe_addr, ext_addr;
    reg [31:0] pe_wdata, ext_wdata;
    wire [31:0] pe_rdata, ext_rdata;
    integer pass_count, fail_count;

    CGLA_Local_Data_Memory dut (
        .CLK(CLK),
        .pe_write_enable_i(pe_we), .pe_read_enable_i(pe_re), .pe_addr_i(pe_addr),
        .pe_write_data_i(pe_wdata), .pe_read_data_o(pe_rdata),
        .ext_write_enable_i(ext_we), .ext_read_enable_i(ext_re), .ext_addr_i(ext_addr),
        .ext_write_data_i(ext_wdata), .ext_read_data_o(ext_rdata)
    );

    initial begin CLK=0; forever #(CLK_PERIOD/2) CLK=~CLK; end

    initial begin
        pe_we=0; pe_re=0; ext_we=0; ext_re=0; pe_addr=0; ext_addr=0;
        pe_wdata=0; ext_wdata=0; pass_count=0; fail_count=0;

        @(negedge CLK); pe_we=1; pe_addr=10'd5; pe_wdata=32'h12345678;
        @(negedge CLK); pe_we=0; pe_re=1; pe_addr=10'd5;
        @(negedge CLK); pe_re=0;
        if (pe_rdata === 32'h12345678) begin pass_count=pass_count+1; $display("[PASS] Port A"); end
        else begin fail_count=fail_count+1; $display("[FAIL] Port A %08h", pe_rdata); end

        @(negedge CLK); ext_we=1; ext_addr=10'd9; ext_wdata=32'hA5A55A5A;
        @(negedge CLK); ext_we=0; ext_re=1; ext_addr=10'd9;
        @(negedge CLK); ext_re=0;
        if (ext_rdata === 32'hA5A55A5A) begin pass_count=pass_count+1; $display("[PASS] Port B"); end
        else begin fail_count=fail_count+1; $display("[FAIL] Port B %08h", ext_rdata); end

        $display("TOTAL=%0d PASS=%0d FAIL=%0d",pass_count+fail_count,pass_count,fail_count);
        #20 $finish;
    end
endmodule
