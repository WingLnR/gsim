`timescale 1ns/1ps

// ====================================================================
// 4x4 systolic array core
//
//   e_in[j] = product over q of T_q[x_j[q], z_j[q]]
//
// Default number format Q2.14 (DATA_W = 16, FRAC_W = 14).
// ====================================================================
module SA_Core #(
    parameter DATA_W      = 16,
    parameter FRAC_W      = 14,
    parameter W_ADDR_BITS = 9,
    parameter R_ADDR_BITS = 9
)(
    input  wire                   CLK,
    input  wire                   RST,

    // Write channel -- Core external interface terminates at SA_Arbiter
    input  wire                   w_addr_valid_i,
    input  wire [31:0]            w_data_i,
    input  wire [W_ADDR_BITS-1:0] w_addr_i,

    // Read channel -- Core external interface terminates at SA_Arbiter
    input  wire                   r_addr_valid_i,
    input  wire [R_ADDR_BITS-1:0] r_addr_i,
    output wire [31:0]            r_data_o
);

    localparam ROWS      = 4;
    localparam COLS      = 4;
    localparam COL_BITS  = 2;
    localparam BANK_BITS = 6;

    // Arbiter -> Input Memory
    wire [31:0]                   input_mem_w_data_w;
    wire [COL_BITS+BANK_BITS-1:0] input_mem_w_index_w;
    wire                          wr_word_w;
    wire                          wr_t_w;
    wire                          wr_k_w;

    // Arbiter <-> FSM
    wire arbiter_load_w;
    wire arbiter_start_w;
    wire arbiter_accum_w;
    wire arbiter_stop_w;
    wire LOAD_ready_w;
    wire READ_ready_w;

    // FSM <-> Datapath / Input Memory
    wire all_inputs_valid_w;
    wire datapath_start_w;
    wire datapath_done_w;
    wire clear_input_valid_w;

    // Input Memory -> Datapath
    wire [COL_BITS+BANK_BITS:0] k_w;
    wire [ROWS*DATA_W-1:0]      t_z_w;
    wire [ROWS*DATA_W-1:0]      t_x_w;
    wire [ROWS*DATA_W-1:0]      t_y_w;
    wire [COLS*BANK_BITS-1:0]   dp_rd_addr_w;
    wire [COLS*ROWS-1:0]        word_x_w;
    wire [COLS*ROWS-1:0]        word_z_w;

    // Datapath <-> Output Memory <-> Arbiter
    wire [COLS-1:0]             out_wr_en_w;
    wire [COLS*BANK_BITS-1:0]   out_wr_addr_w;
    wire [COLS*DATA_W-1:0]      out_wr_data_w;
    wire [COLS*DATA_W-1:0]      out_rd_data_w;
    wire [BANK_BITS-1:0]        core_rd_addr_w;

    SA_Arbiter #(
        .DATA_W     (DATA_W),
        .COLS       (COLS),
        .COL_BITS   (COL_BITS),
        .BANK_BITS  (BANK_BITS),
        .W_ADDR_BITS(W_ADDR_BITS),
        .R_ADDR_BITS(R_ADDR_BITS)
    ) u_SA_Arbiter (
        .CLK                  (CLK),
        .RST                  (RST),
        .w_addr_valid_i       (w_addr_valid_i),
        .w_data_i             (w_data_i),
        .w_addr_i             (w_addr_i),
        .r_addr_valid_i       (r_addr_valid_i),
        .r_addr_i             (r_addr_i),
        .r_data_o             (r_data_o),

        .input_mem_w_data_o   (input_mem_w_data_w),
        .input_mem_w_index_o  (input_mem_w_index_w),
        .wr_word_o            (wr_word_w),
        .wr_t_o               (wr_t_w),
        .wr_k_o               (wr_k_w),

        .arbiter_load_o       (arbiter_load_w),
        .arbiter_start_o      (arbiter_start_w),
        .arbiter_accum_o      (arbiter_accum_w),
        .arbiter_stop_o       (arbiter_stop_w),
        .LOAD_ready_i         (LOAD_ready_w),
        .READ_ready_i         (READ_ready_w),

        .output_mem_rd_addr_o (core_rd_addr_w),
        .output_mem_r_data_i  (out_rd_data_w)
    );

    SA_FSM_CTRL u_SA_FSM_CTRL (
        .CLK                 (CLK),
        .RST                 (RST),
        .arbiter_load_i      (arbiter_load_w),
        .arbiter_start_i     (arbiter_start_w),
        .arbiter_stop_i      (arbiter_stop_w),
        .all_inputs_valid_i  (all_inputs_valid_w),
        .datapath_done_i     (datapath_done_w),
        .datapath_start_o    (datapath_start_w),
        .clear_input_valid_o (clear_input_valid_w),
        .LOAD_ready_o        (LOAD_ready_w),
        .READ_ready_o        (READ_ready_w)
    );

    SA_Input_Memory #(
        .DATA_W   (DATA_W),
        .ROWS     (ROWS),
        .COLS     (COLS),
        .COL_BITS (COL_BITS),
        .BANK_BITS(BANK_BITS)
    ) u_SA_Input_Memory (
        .CLK                (CLK),
        .RST                (RST),
        .clear_valid_i      (clear_input_valid_w),
        .w_data_i           (input_mem_w_data_w),
        .w_index_i          (input_mem_w_index_w),
        .wr_word_i          (wr_word_w),
        .wr_t_i             (wr_t_w),
        .wr_k_i             (wr_k_w),
        .rd_addr_i          (dp_rd_addr_w),
        .word_x_o           (word_x_w),
        .word_z_o           (word_z_w),
        .t_z_o              (t_z_w),
        .t_x_o              (t_x_w),
        .t_y_o              (t_y_w),
        .k_o                (k_w),
        .all_inputs_valid_o (all_inputs_valid_w)
    );

    SA_Datapath #(
        .DATA_W   (DATA_W),
        .FRAC_W   (FRAC_W),
        .ROWS     (ROWS),
        .COLS     (COLS),
        .COL_BITS (COL_BITS),
        .BANK_BITS(BANK_BITS)
    ) u_SA_Datapath (
        .CLK       (CLK),
        .RST       (RST),
        .start_i   (datapath_start_w),
        .accum_i   (arbiter_accum_w),
        .done_o    (datapath_done_w),
        .k_i       (k_w),
        .t_z_i     (t_z_w),
        .t_x_i     (t_x_w),
        .t_y_i     (t_y_w),
        .rd_addr_o (dp_rd_addr_w),
        .word_x_i  (word_x_w),
        .word_z_i  (word_z_w),
        .prev_e_i  (out_rd_data_w),
        .wr_en_o   (out_wr_en_w),
        .wr_addr_o (out_wr_addr_w),
        .wr_data_o (out_wr_data_w)
    );

    SA_Output_Memory #(
        .DATA_W   (DATA_W),
        .COLS     (COLS),
        .BANK_BITS(BANK_BITS)
    ) u_SA_Output_Memory (
        .CLK            (CLK),
        .wr_en_i        (out_wr_en_w),
        .wr_addr_i      (out_wr_addr_w),
        .wr_data_i      (out_wr_data_w),
        .core_read_i    (READ_ready_w),
        .core_rd_addr_i (core_rd_addr_w),
        .dp_rd_addr_i   (dp_rd_addr_w),
        .rd_data_o      (out_rd_data_w)
    );

endmodule
