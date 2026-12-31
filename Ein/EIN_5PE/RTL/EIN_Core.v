`timescale 1ns/1ps

// ====================================================================
// 5-PE ring for e_in of free-fermion Pauli strings, up to 10 qubits
//
//   e = open[p] * pass[p+1] * ... * pass[q-1] * close[q]     (p < q)
//
//   Core -> EIN_Arbiter -> EIN_Input_Memory -> EIN_Arbiter -> EIN_Datapath
//   EIN_Datapath -> EIN_Arbiter -> EIN_Output_Memory -> EIN_Arbiter -> Core
//
// 15 multipliers. Default number format Q2.30 (DATA_W = 32, FRAC_W = 30).
// ====================================================================
module EIN_Core #(
    parameter DATA_W      = 32,
    parameter FRAC_W      = 30,
    parameter W_ADDR_BITS = 9,
    parameter R_ADDR_BITS = 12
)(
    input  wire                   CLK,
    input  wire                   RST,

    // Write channel -- Core external interface terminates at EIN_Arbiter
    input  wire                   w_addr_valid_i,
    input  wire [31:0]            w_data_i,
    input  wire [W_ADDR_BITS-1:0] w_addr_i,

    // Read channel -- Core external interface terminates at EIN_Arbiter
    input  wire                   r_addr_valid_i,
    input  wire [R_ADDR_BITS-1:0] r_addr_i,
    output wire [31:0]            r_data_o
);

    localparam NQ    = 10;      // qubits
    localparam CNT_W = 5;       // index of S inside one bank

    // Arbiter -> Input Memory
    wire [31:0]               input_mem_w_data_w;
    wire [6:0]                input_mem_w_index_w;
    wire                      wr_t_w;
    wire                      wr_n_w;

    // Input Memory -> Arbiter
    wire [NQ*DATA_W-1:0]      input_mem_open_x_w;
    wire [NQ*DATA_W-1:0]      input_mem_open_y_w;
    wire [NQ*DATA_W-1:0]      input_mem_close_x_w;
    wire [NQ*DATA_W-1:0]      input_mem_close_y_w;
    wire [NQ*DATA_W-1:0]      input_mem_pass_w;
    wire [3:0]                input_mem_n_w;
    wire                      input_mem_all_valid_w;

    // Arbiter -> Datapath / FSM
    wire [NQ*DATA_W-1:0]      datapath_open_x_w;
    wire [NQ*DATA_W-1:0]      datapath_open_y_w;
    wire [NQ*DATA_W-1:0]      datapath_close_x_w;
    wire [NQ*DATA_W-1:0]      datapath_close_y_w;
    wire [NQ*DATA_W-1:0]      datapath_pass_w;
    wire [3:0]                datapath_n_w;
    wire                      datapath_ext_w;
    wire                      datapath_bank_w;
    wire                      all_inputs_valid_w;

    // Arbiter -> FSM controller command signals
    wire                      arbiter_load_w;
    wire                      arbiter_start_w;
    wire                      arbiter_stop_w;

    // FSM controller signals
    wire                      datapath_start_w;
    wire                      clear_input_valid_w;
    wire                      write_output_w;
    wire                      LOAD_ready_w;
    wire                      READ_ready_w;

    // Datapath -> Arbiter
    wire                      datapath_done_w;
    wire                      datapath_res_bank_w;
    wire [4:0]                datapath_res_valid_w;
    wire [5*(CNT_W+1)-1:0]    datapath_res_addr_w;
    wire [5*DATA_W-1:0]       datapath_res_x_w;
    wire [5*DATA_W-1:0]       datapath_res_y_w;

    // Arbiter -> Output Memory -> Arbiter
    wire                      output_mem_bank_w;
    wire [4:0]                output_mem_wr_en_w;
    wire [5*(CNT_W+1)-1:0]    output_mem_wr_addr_w;
    wire [5*DATA_W-1:0]       output_mem_x_w;
    wire [5*DATA_W-1:0]       output_mem_y_w;
    wire                      output_mem_read_enable_w;
    wire [CNT_W+1:0]          output_mem_rd_addr_w;
    wire [5*DATA_W-1:0]       output_mem_r_x_w;
    wire [5*DATA_W-1:0]       output_mem_r_y_w;

    EIN_Arbiter #(
        .DATA_W      (DATA_W),
        .NQ          (NQ),
        .CNT_W       (CNT_W),
        .W_ADDR_BITS (W_ADDR_BITS),
        .R_ADDR_BITS (R_ADDR_BITS)
    ) u_EIN_Arbiter (
        .CLK                      (CLK),
        .RST                      (RST),
        .w_addr_valid_i           (w_addr_valid_i),
        .w_data_i                 (w_data_i),
        .w_addr_i                 (w_addr_i),
        .r_addr_valid_i           (r_addr_valid_i),
        .r_addr_i                 (r_addr_i),
        .r_data_o                 (r_data_o),
        .input_mem_w_data_o       (input_mem_w_data_w),
        .input_mem_w_index_o      (input_mem_w_index_w),
        .wr_t_o                   (wr_t_w),
        .wr_n_o                   (wr_n_w),
        .input_mem_open_x_i       (input_mem_open_x_w),
        .input_mem_open_y_i       (input_mem_open_y_w),
        .input_mem_close_x_i      (input_mem_close_x_w),
        .input_mem_close_y_i      (input_mem_close_y_w),
        .input_mem_pass_i         (input_mem_pass_w),
        .input_mem_n_i            (input_mem_n_w),
        .input_mem_all_valid_i    (input_mem_all_valid_w),
        .datapath_open_x_o        (datapath_open_x_w),
        .datapath_open_y_o        (datapath_open_y_w),
        .datapath_close_x_o       (datapath_close_x_w),
        .datapath_close_y_o       (datapath_close_y_w),
        .datapath_pass_o          (datapath_pass_w),
        .datapath_n_o             (datapath_n_w),
        .datapath_ext_o           (datapath_ext_w),
        .datapath_bank_o          (datapath_bank_w),
        .all_inputs_valid_o       (all_inputs_valid_w),
        .arbiter_load_o           (arbiter_load_w),
        .arbiter_start_o          (arbiter_start_w),
        .arbiter_stop_o           (arbiter_stop_w),
        .LOAD_ready_i             (LOAD_ready_w),
        .READ_ready_i             (READ_ready_w),
        .datapath_bank_i          (datapath_res_bank_w),
        .datapath_res_valid_i     (datapath_res_valid_w),
        .datapath_res_addr_i      (datapath_res_addr_w),
        .datapath_res_x_i         (datapath_res_x_w),
        .datapath_res_y_i         (datapath_res_y_w),
        .output_mem_bank_o        (output_mem_bank_w),
        .output_mem_wr_en_o       (output_mem_wr_en_w),
        .output_mem_wr_addr_o     (output_mem_wr_addr_w),
        .output_mem_x_o           (output_mem_x_w),
        .output_mem_y_o           (output_mem_y_w),
        .output_mem_read_enable_o (output_mem_read_enable_w),
        .output_mem_rd_addr_o     (output_mem_rd_addr_w),
        .output_mem_r_x_i         (output_mem_r_x_w),
        .output_mem_r_y_i         (output_mem_r_y_w)
    );

    EIN_Input_Memory #(
        .DATA_W (DATA_W),
        .NQ     (NQ)
    ) u_EIN_Input_Memory (
        .CLK                (CLK),
        .RST                (RST),
        .clear_valid_i      (clear_input_valid_w),
        .w_data_i           (input_mem_w_data_w),
        .w_index_i          (input_mem_w_index_w),
        .wr_t_i             (wr_t_w),
        .wr_n_i             (wr_n_w),
        .open_x_o           (input_mem_open_x_w),
        .open_y_o           (input_mem_open_y_w),
        .close_x_o          (input_mem_close_x_w),
        .close_y_o          (input_mem_close_y_w),
        .pass_o             (input_mem_pass_w),
        .n_o                (input_mem_n_w),
        .all_inputs_valid_o (input_mem_all_valid_w)
    );

    EIN_FSM_CTRL u_EIN_FSM_CTRL (
        .CLK                 (CLK),
        .RST                 (RST),
        .arbiter_load_i      (arbiter_load_w),
        .arbiter_start_i     (arbiter_start_w),
        .arbiter_stop_i      (arbiter_stop_w),
        .all_inputs_valid_i  (all_inputs_valid_w),
        .datapath_done_i     (datapath_done_w),
        .datapath_start_o    (datapath_start_w),
        .clear_input_valid_o (clear_input_valid_w),
        .write_output_o      (write_output_w),
        .LOAD_ready_o        (LOAD_ready_w),
        .READ_ready_o        (READ_ready_w)
    );

    EIN_Datapath #(
        .DATA_W (DATA_W),
        .FRAC_W (FRAC_W),
        .CNT_W  (CNT_W)
    ) u_EIN_Datapath (
        .CLK         (CLK),
        .RST         (RST),
        .start_i     (datapath_start_w),
        .ext_i       (datapath_ext_w),
        .bank_i      (datapath_bank_w),
        .done_o      (datapath_done_w),
        .n_i         (datapath_n_w),
        .open_x_i    (datapath_open_x_w),
        .open_y_i    (datapath_open_y_w),
        .close_x_i   (datapath_close_x_w),
        .close_y_i   (datapath_close_y_w),
        .pass_i      (datapath_pass_w),
        .bank_o      (datapath_res_bank_w),
        .res_valid_o (datapath_res_valid_w),
        .res_addr_o  (datapath_res_addr_w),
        .res_x_o     (datapath_res_x_w),
        .res_y_o     (datapath_res_y_w)
    );

    EIN_Output_Memory #(
        .DATA_W (DATA_W),
        .CNT_W  (CNT_W)
    ) u_EIN_Output_Memory (
        .CLK            (CLK),
        .write_enable_i (write_output_w),
        .bank_i         (output_mem_bank_w),
        .wr_en_i        (output_mem_wr_en_w),
        .wr_addr_i      (output_mem_wr_addr_w),
        .wr_x_i         (output_mem_x_w),
        .wr_y_i         (output_mem_y_w),
        .read_enable_i  (output_mem_read_enable_w),
        .rd_addr_i      (output_mem_rd_addr_w),
        .rd_x_o         (output_mem_r_x_w),
        .rd_y_o         (output_mem_r_y_w)
    );

endmodule
