`timescale 1ns/1ps

module CGLA_PE (
    input  wire        CLK,
    input  wire        RST,
    input  wire        execute_i,
    input  wire [15:0] instruction_i,
    input  wire [31:0] S1_i,
    input  wire [31:0] S2_i,
    output wire [31:0] D1_o,
    output wire [31:0] D2_o,

    // External/Arbiter side of this PE local BRAM (Port B)
    input  wire        ext_mem_write_enable_i,
    input  wire        ext_mem_read_enable_i,
    input  wire [9:0]  ext_mem_addr_i,
    input  wire [31:0] ext_mem_write_data_i,
    output wire [31:0] ext_mem_read_data_o
);
    wire [3:0]  alu_op_w;
    wire        mux_select_w;
    wire        lsu_op_w;
    wire [9:0]  addr_w;
    wire [31:0] alu_result_w;

    wire        pe_mem_read_enable_w;
    wire        pe_mem_write_enable_w;
    wire [9:0]  pe_mem_addr_w;
    wire [31:0] pe_mem_write_data_w;
    wire [31:0] pe_mem_read_data_w;

    reg  [31:0] d1_r;
    reg  [31:0] d2_pass_r;
    reg         d2_select_mem_r;
    reg  [15:0] instruction_r;

    assign alu_op_w      = instruction_i[15:12];
    assign mux_select_w  = instruction_i[11];
    assign lsu_op_w      = instruction_i[10];
    assign addr_w        = instruction_i[9:0];

    CGLA_ALU u_CGLA_ALU (
        .S1_i      (S1_i),
        .S2_i      (S2_i),
        .ALU_OP_i  (alu_op_w),
        .result_o  (alu_result_w)
    );

    CGLA_LSU u_CGLA_LSU (
        .execute_i           (execute_i),
        .mux_select_i        (mux_select_w),
        .lsu_op_i            (lsu_op_w),
        .addr_i              (addr_w),
        .store_data_i        (S1_i),
        .mem_read_enable_o   (pe_mem_read_enable_w),
        .mem_write_enable_o  (pe_mem_write_enable_w),
        .mem_addr_o          (pe_mem_addr_w),
        .mem_write_data_o    (pe_mem_write_data_w)
    );

    CGLA_Local_Data_Memory u_CGLA_Local_Data_Memory (
        .CLK                    (CLK),
        .pe_write_enable_i      (pe_mem_write_enable_w),
        .pe_read_enable_i       (pe_mem_read_enable_w),
        .pe_addr_i              (pe_mem_addr_w),
        .pe_write_data_i        (pe_mem_write_data_w),
        .pe_read_data_o         (pe_mem_read_data_w),
        .ext_write_enable_i     (ext_mem_write_enable_i),
        .ext_read_enable_i      (ext_mem_read_enable_i),
        .ext_addr_i             (ext_mem_addr_i),
        .ext_write_data_i       (ext_mem_write_data_i),
        .ext_read_data_o        (ext_mem_read_data_o)
    );

    // D1 is the registered ALU result. D2 holds S2 for EX/SW and directly
    // exposes the synchronous BRAM Port-A read register for LW.
    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            d1_r            <= 32'b0;
            d2_pass_r       <= 32'b0;
            d2_select_mem_r <= 1'b0;
            instruction_r   <= 16'b0;
        end else if (execute_i) begin
            d1_r            <= alu_result_w;
            d2_pass_r       <= S2_i;
            d2_select_mem_r <= mux_select_w;
            instruction_r   <= instruction_i;
        end
    end

    assign D1_o = d1_r;
    assign D2_o = d2_select_mem_r ? pe_mem_read_data_w : d2_pass_r;
endmodule
