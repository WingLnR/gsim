`timescale 1ns/1ps

// ====================================================================
// Opener (q0) -> mux -> PE1 -> PE2 -> PE3 -> PE4 -> PE5 -> FIFO -> mux
//
//   trip 1: PE j works for qubit j       (j = 1..5)
//   trip 2: PE j works for qubit j + 5   (only when n > 6)
//
// Trip 2 enters PE1 at a fixed cycle that guarantees every PE has
// finished its first role when the first S of trip 2 reaches it:
//   T2 = max(7, 2n - 9 + EXT)      cycle 0 = first cycle after START
//
// Packed ports: qubit q is at [q*DATA_W +: DATA_W], PE j at index j-1.
// ====================================================================
module EIN_Datapath #(
    parameter DATA_W = 32,
    parameter FRAC_W = 30,
    parameter CNT_W  = 5
)(
    input  wire                 CLK,
    input  wire                 RST,

    // From / toward EIN_FSM_CTRL
    input  wire                 start_i,
    input  wire                 ext_i,
    input  wire                 bank_i,
    output wire                 done_o,

    // From EIN_Input_Memory
    input  wire [3:0]           n_i,
    input  wire [10*DATA_W-1:0] open_x_i,
    input  wire [10*DATA_W-1:0] open_y_i,
    input  wire [10*DATA_W-1:0] close_x_i,
    input  wire [10*DATA_W-1:0] close_y_i,
    input  wire [10*DATA_W-1:0] pass_i,

    // Toward EIN_Output_Memory, address = {role, index of S}
    output wire                 bank_o,
    output wire [4:0]           res_valid_o,
    output wire [5*(CNT_W+1)-1:0] res_addr_o,
    output wire [5*DATA_W-1:0]  res_x_o,
    output wire [5*DATA_W-1:0]  res_y_o
);

    // ================================================================
    // Options and start cycle of trip 2
    // ================================================================
    reg       ext_r;
    reg       bank_r;
    reg [5:0] cycle_r;
    reg [5:0] trip2_r;

    wire [5:0] trip2_w = {1'b0, n_i, 1'b0} + {5'b0, ext_i};     // 2n + EXT

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            ext_r   <= 1'b0;
            bank_r  <= 1'b0;
            cycle_r <= 6'd63;
            trip2_r <= 6'd7;
        end else if (start_i) begin
            ext_r   <= ext_i;
            bank_r  <= bank_i;
            cycle_r <= 6'd0;
            trip2_r <= (trip2_w > 6'd16) ? (trip2_w - 6'd9) : 6'd7;
        end else if (cycle_r != 6'd63) begin
            cycle_r <= cycle_r + 1'b1;
        end
    end

    assign bank_o = bank_r;

    // ================================================================
    // Opener, return FIFO and input mux of PE1
    // ================================================================
    wire              op_valid_w;
    wire              op_last_w;
    wire [DATA_W-1:0] op_s_w;

    wire              fifo_empty_w;
    wire [DATA_W:0]   fifo_data_w;
    wire              fifo_read_w = !fifo_empty_w && (cycle_r >= trip2_r);

    // Link k goes into PE k+1, link 5 leaves PE5
    wire              s_valid_w [0:5];
    wire              s_last_w  [0:5];
    wire [DATA_W-1:0] s_w       [0:5];

    EIN_Opener #(
        .DATA_W(DATA_W)
    ) u_EIN_Opener (
        .CLK       (CLK),
        .RST       (RST),
        .start_i   (start_i),
        .ext_i     (ext_r),
        .open_x_i  (open_x_i[0 +: DATA_W]),
        .open_y_i  (open_y_i[0 +: DATA_W]),
        .pass_i    (pass_i  [0 +: DATA_W]),
        .s_valid_o (op_valid_w),
        .s_last_o  (op_last_w),
        .s_o       (op_s_w)
    );

    EIN_FIFO #(
        .WIDTH(DATA_W + 1),
        .ABITS(3)
    ) u_EIN_FIFO (
        .CLK       (CLK),
        .RST       (RST),
        .clear_i   (start_i),
        .wr_en_i   (s_valid_w[5]),
        .wr_data_i ({s_last_w[5], s_w[5]}),
        .rd_en_i   (fifo_read_w),
        .rd_data_o (fifo_data_w),
        .empty_o   (fifo_empty_w)
    );

    assign s_valid_w[0] = fifo_read_w || op_valid_w;
    assign s_last_w [0] = fifo_read_w ? fifo_data_w[DATA_W]     : op_last_w;
    assign s_w      [0] = fifo_read_w ? fifo_data_w[DATA_W-1:0] : op_s_w;

    // ================================================================
    // PE1..PE5
    // ================================================================
    wire [4:0] done_w;

    genvar k;
    generate
        for (k = 0; k < 5; k = k + 1) begin : g_pe
            wire [5*DATA_W-1:0] table0_w;
            wire [5*DATA_W-1:0] table1_w;

            assign table0_w = {pass_i   [(k+1)*DATA_W +: DATA_W],
                               close_y_i[(k+1)*DATA_W +: DATA_W],
                               close_x_i[(k+1)*DATA_W +: DATA_W],
                               open_y_i [(k+1)*DATA_W +: DATA_W],
                               open_x_i [(k+1)*DATA_W +: DATA_W]};

            if (k < 4) begin : g_role1
                assign table1_w = {pass_i   [(k+6)*DATA_W +: DATA_W],
                                   close_y_i[(k+6)*DATA_W +: DATA_W],
                                   close_x_i[(k+6)*DATA_W +: DATA_W],
                                   open_y_i [(k+6)*DATA_W +: DATA_W],
                                   open_x_i [(k+6)*DATA_W +: DATA_W]};
            end else begin : g_no_role1
                assign table1_w = {(5*DATA_W){1'b0}};       // no qubit 10
            end

            EIN_PE #(
                .DATA_W(DATA_W),
                .FRAC_W(FRAC_W),
                .CNT_W (CNT_W)
            ) u_EIN_PE (
                .CLK         (CLK),
                .RST         (RST),
                .clear_i     (start_i),
                .table0_i    (table0_w),
                .table1_i    (table1_w),
                .end0_i      (n_i == k + 2),
                .end1_i      (n_i == k + 7),
                .s_valid_i   (s_valid_w[k]),
                .s_last_i    (s_last_w [k]),
                .s_i         (s_w      [k]),
                .s_valid_o   (s_valid_w[k+1]),
                .s_last_o    (s_last_w [k+1]),
                .s_o         (s_w      [k+1]),
                .res_valid_o (res_valid_o[k]),
                .res_addr_o  (res_addr_o[k*(CNT_W+1) +: CNT_W+1]),
                .res_x_o     (res_x_o[k*DATA_W +: DATA_W]),
                .res_y_o     (res_y_o[k*DATA_W +: DATA_W]),
                .done_o      (done_w[k])
            );
        end
    endgenerate

    assign done_o = |done_w;

endmodule
