`timescale 1ns/1ps

module CGLA_Core (
    input  wire        CLK,
    input  wire        RST,

    input  wire        w_valid_i,
    input  wire [31:0] w_addr_i,
    input  wire [31:0] w_data_i,
    output wire        w_ready_o,

    input  wire        r_valid_i,
    input  wire [31:0] r_addr_i,
    output wire [31:0] r_data_o,
    output wire        r_data_valid_o,
    output wire        r_ready_o
);
    wire load_cmd_w, start_cmd_w, stop_cmd_w;
    wire [10:0] program_word_count_w;
    wire idle_w, load_w, exec_w, read_w;
    wire dispatch_start_w, dispatch_done_w;

    wire imem_write_enable_w;
    wire [9:0] imem_write_addr_w;
    wire [63:0] imem_write_data_w;
    wire imem_read_enable_w;
    wire [9:0] imem_read_addr_w;
    wire [63:0] imem_read_data_w;

    wire issue_valid_w;
    wire [2:0] issue_phase_w;
    wire [63:0] issue_instruction_w;
    wire [9:0] current_pc_w;

    wire [15:0] ext_mem_we_w;
    wire [15:0] ext_mem_re_w;
    wire [159:0] ext_mem_addr_w;
    wire [511:0] ext_mem_wdata_w;
    wire [511:0] ext_mem_rdata_w;

    CGLA_Arbiter u_CGLA_Arbiter (
        .CLK(CLK), .RST(RST),
        .w_valid_i(w_valid_i), .w_addr_i(w_addr_i), .w_data_i(w_data_i), .w_ready_o(w_ready_o),
        .r_valid_i(r_valid_i), .r_addr_i(r_addr_i), .r_data_o(r_data_o),
        .r_data_valid_o(r_data_valid_o), .r_ready_o(r_ready_o),
        .idle_i(idle_w), .load_i(load_w), .exec_i(exec_w), .read_i(read_w), .current_pc_i(current_pc_w),
        .load_cmd_o(load_cmd_w), .start_cmd_o(start_cmd_w), .stop_cmd_o(stop_cmd_w),
        .program_word_count_o(program_word_count_w),
        .imem_write_enable_o(imem_write_enable_w), .imem_write_addr_o(imem_write_addr_w),
        .imem_write_data_o(imem_write_data_w),
        .ext_mem_write_enable_o(ext_mem_we_w), .ext_mem_read_enable_o(ext_mem_re_w),
        .ext_mem_addr_o(ext_mem_addr_w), .ext_mem_write_data_o(ext_mem_wdata_w),
        .ext_mem_read_data_i(ext_mem_rdata_w)
    );

    CGLA_FSM_CTRL u_CGLA_FSM_CTRL (
        .CLK(CLK), .RST(RST), .load_cmd_i(load_cmd_w), .start_cmd_i(start_cmd_w),
        .stop_cmd_i(stop_cmd_w), .dispatch_done_i(dispatch_done_w),
        .dispatch_start_o(dispatch_start_w), .exec_enable_o(),
        .idle_o(idle_w), .load_o(load_w), .exec_o(exec_w), .read_o(read_w)
    );

    CGLA_Instruction_Memory u_CGLA_Instruction_Memory (
        .CLK(CLK), .write_enable_i(imem_write_enable_w), .write_addr_i(imem_write_addr_w),
        .write_data_i(imem_write_data_w), .read_enable_i(imem_read_enable_w),
        .read_addr_i(imem_read_addr_w), .read_data_o(imem_read_data_w)
    );

    CGLA_Instruction_Dispatch u_CGLA_Instruction_Dispatch (
        .CLK(CLK), .RST(RST), .start_i(dispatch_start_w), .exec_enable_i(exec_w),
        .program_word_count_i(program_word_count_w), .imem_read_enable_o(imem_read_enable_w),
        .imem_read_addr_o(imem_read_addr_w), .imem_read_data_i(imem_read_data_w),
        .issue_valid_o(issue_valid_w), .issue_phase_o(issue_phase_w),
        .issue_instruction_o(issue_instruction_w), .current_pc_o(current_pc_w), .done_o(dispatch_done_w)
    );

    CGLA_PEA u_CGLA_PEA (
        .CLK(CLK), .RST(RST), .execute_valid_i(issue_valid_w && exec_w),
        .execute_phase_i(issue_phase_w), .instruction_i(issue_instruction_w),
        .ext_mem_write_enable_i(ext_mem_we_w), .ext_mem_read_enable_i(ext_mem_re_w),
        .ext_mem_addr_i(ext_mem_addr_w), .ext_mem_write_data_i(ext_mem_wdata_w),
        .ext_mem_read_data_o(ext_mem_rdata_w)
    );
endmodule
