`timescale 1ns/1ps

module TB_CGLA_PE;
    parameter CLK_PERIOD=10;
    reg CLK,RST,execute_i;
    reg [15:0] instruction_i;
    reg [31:0] S1_i,S2_i;
    wire [31:0] D1_o,D2_o;
    reg ext_we,ext_re;
    reg [9:0] ext_addr;
    reg [31:0] ext_wdata;
    wire [31:0] ext_rdata;
    integer pass_count,fail_count;

    CGLA_PE dut(
        .CLK(CLK),.RST(RST),.execute_i(execute_i),.instruction_i(instruction_i),
        .S1_i(S1_i),.S2_i(S2_i),.D1_o(D1_o),.D2_o(D2_o),
        .ext_mem_write_enable_i(ext_we),.ext_mem_read_enable_i(ext_re),
        .ext_mem_addr_i(ext_addr),.ext_mem_write_data_i(ext_wdata),.ext_mem_read_data_o(ext_rdata)
    );
    initial begin CLK=0; forever #(CLK_PERIOD/2) CLK=~CLK; end

    initial begin
        RST=0; execute_i=0; instruction_i=0; S1_i=0; S2_i=0;
        ext_we=0;ext_re=0;ext_addr=0;ext_wdata=0;pass_count=0;fail_count=0;
        repeat(2) @(posedge CLK); @(negedge CLK); RST=1;

        // ADD
        @(negedge CLK); S1_i=10;S2_i=20;instruction_i=16'h1000;execute_i=1;
        @(negedge CLK); execute_i=0;
        if(D1_o===30 && D2_o===20) begin pass_count=pass_count+1;$display("[PASS] EX ADD");end
        else begin fail_count=fail_count+1;$display("[FAIL] EX ADD D1=%h D2=%h",D1_o,D2_o);end

        // Initialize local memory through external Port B.
        @(negedge CLK); ext_we=1;ext_addr=10'd3;ext_wdata=32'hDEADBEEF;
        @(negedge CLK); ext_we=0;
        // LW: NOP, mux=1, lsu=0, addr=3 => 0x0803
        S1_i=32'h55;S2_i=32'h66;instruction_i=16'h0803;execute_i=1;
        @(negedge CLK); execute_i=0;
        if(D1_o===32'h55 && D2_o===32'hDEADBEEF) begin pass_count=pass_count+1;$display("[PASS] LW direct local BRAM");end
        else begin fail_count=fail_count+1;$display("[FAIL] LW D1=%h D2=%h",D1_o,D2_o);end

        // SW: NOP,mux=0,lsu=1,addr=4 => 0x0404
        @(negedge CLK); S1_i=32'hCAFEBABE;S2_i=32'h11111111;instruction_i=16'h0404;execute_i=1;
        @(negedge CLK); execute_i=0;
        ext_re=1;ext_addr=10'd4;
        @(negedge CLK); ext_re=0;
        if(ext_rdata===32'hCAFEBABE) begin pass_count=pass_count+1;$display("[PASS] SW direct local BRAM");end
        else begin fail_count=fail_count+1;$display("[FAIL] SW readback=%h",ext_rdata);end

        $display("TOTAL=%0d PASS=%0d FAIL=%0d",pass_count+fail_count,pass_count,fail_count);
        #20 $finish;
    end
endmodule
