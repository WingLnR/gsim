`timescale 1ns/1ps

// ====================================================================
// Input memory: 5 registers per qubit + number of qubits n
//
//   index = {qubit[3:0], sel[2:0]}
//   sel 0: open_x    1: open_y    2: close_x    3: close_y    4: pass
//       5: open_x and close_x together
//       6: open_y and close_y together
//
// Values are kept after START, but every table of qubits 0..n-1 must be
// written again before the next START.
// ====================================================================
module EIN_Input_Memory #(
    parameter DATA_W = 32,
    parameter NQ     = 10
)(
    input  wire                 CLK,
    input  wire                 RST,

    input  wire                 clear_valid_i,

    // Write side, from EIN_Arbiter
    input  wire [31:0]          w_data_i,
    input  wire [6:0]           w_index_i,
    input  wire                 wr_t_i,
    input  wire                 wr_n_i,

    // Toward EIN_Datapath / EIN_Arbiter
    output wire [NQ*DATA_W-1:0] open_x_o,
    output wire [NQ*DATA_W-1:0] open_y_o,
    output wire [NQ*DATA_W-1:0] close_x_o,
    output wire [NQ*DATA_W-1:0] close_y_o,
    output wire [NQ*DATA_W-1:0] pass_o,
    output wire [3:0]           n_o,
    output wire                 all_inputs_valid_o
);

    // ================================================================
    // n register, valid range 2..NQ
    // ================================================================
    reg [3:0] n_r;
    reg       valid_n_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            n_r       <= 4'd0;
            valid_n_r <= 1'b0;
        end else if (wr_n_i) begin
            n_r       <= w_data_i[3:0];
            valid_n_r <= (w_data_i >= 32'd2) && (w_data_i <= NQ);
        end
    end

    assign n_o = n_r;

    // ================================================================
    // Tables
    // ================================================================
    wire [2:0]    sel_w = w_index_i[2:0];
    wire [NQ-1:0] table_ok_w;

    genvar q;
    generate
        for (q = 0; q < NQ; q = q + 1) begin : g_t
            reg [DATA_W-1:0] open_x_r;
            reg [DATA_W-1:0] open_y_r;
            reg [DATA_W-1:0] close_x_r;
            reg [DATA_W-1:0] close_y_r;
            reg [DATA_W-1:0] pass_r;
            reg [4:0]        valid_r;

            wire hit_w = wr_t_i && (w_index_i[6:3] == q);

            wire [4:0] wr_w;
            assign wr_w[0] = hit_w && ((sel_w == 3'd0) || (sel_w == 3'd5));
            assign wr_w[1] = hit_w && ((sel_w == 3'd1) || (sel_w == 3'd6));
            assign wr_w[2] = hit_w && ((sel_w == 3'd2) || (sel_w == 3'd5));
            assign wr_w[3] = hit_w && ((sel_w == 3'd3) || (sel_w == 3'd6));
            assign wr_w[4] = hit_w &&  (sel_w == 3'd4);

            always @(posedge CLK or negedge RST) begin
                if (!RST) begin
                    open_x_r  <= {DATA_W{1'b0}};
                    open_y_r  <= {DATA_W{1'b0}};
                    close_x_r <= {DATA_W{1'b0}};
                    close_y_r <= {DATA_W{1'b0}};
                    pass_r    <= {DATA_W{1'b0}};
                    valid_r   <= 5'b0;
                end else begin
                    if (wr_w[0]) open_x_r  <= w_data_i[DATA_W-1:0];
                    if (wr_w[1]) open_y_r  <= w_data_i[DATA_W-1:0];
                    if (wr_w[2]) close_x_r <= w_data_i[DATA_W-1:0];
                    if (wr_w[3]) close_y_r <= w_data_i[DATA_W-1:0];
                    if (wr_w[4]) pass_r    <= w_data_i[DATA_W-1:0];

                    if (clear_valid_i) valid_r <= 5'b0;
                    else               valid_r <= valid_r | wr_w;
                end
            end

            assign open_x_o [q*DATA_W +: DATA_W] = open_x_r;
            assign open_y_o [q*DATA_W +: DATA_W] = open_y_r;
            assign close_x_o[q*DATA_W +: DATA_W] = close_x_r;
            assign close_y_o[q*DATA_W +: DATA_W] = close_y_r;
            assign pass_o   [q*DATA_W +: DATA_W] = pass_r;

            // Qubits n and above are not needed
            assign table_ok_w[q] = (&valid_r) || (q >= n_r);
        end
    endgenerate

    assign all_inputs_valid_o = valid_n_r && (&table_ok_w);

endmodule
