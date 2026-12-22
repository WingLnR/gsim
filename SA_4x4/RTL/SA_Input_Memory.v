`timescale 1ns/1ps

// ====================================================================
// Input memory
//   - Pauli words : COLS banks, word j in bank j % COLS (sync read)
//   - Bloch table : 3 registers per row (z, x, y)
//   - K           : number of Pauli words
//
// Pauli words and K are kept after START, so a new input state only
// needs a new Bloch table. The Bloch table must be rewritten each time.
// ====================================================================
module SA_Input_Memory #(
    parameter DATA_W    = 16,
    parameter ROWS      = 4,
    parameter COLS      = 4,
    parameter COL_BITS  = 2,
    parameter BANK_BITS = 6
)(
    input  wire                          CLK,
    input  wire                          RST,

    input  wire                          clear_valid_i,

    // Write side, from SA_Arbiter
    input  wire [31:0]                   w_data_i,
    input  wire [COL_BITS+BANK_BITS-1:0] w_index_i,
    input  wire                          wr_word_i,
    input  wire                          wr_t_i,
    input  wire                          wr_k_i,

    // Read side, toward SA_Datapath
    input  wire [COLS*BANK_BITS-1:0]     rd_addr_i,
    output wire [COLS*ROWS-1:0]          word_x_o,
    output wire [COLS*ROWS-1:0]          word_z_o,
    output wire [ROWS*DATA_W-1:0]        t_z_o,
    output wire [ROWS*DATA_W-1:0]        t_x_o,
    output wire [ROWS*DATA_W-1:0]        t_y_o,
    output wire [COL_BITS+BANK_BITS:0]   k_o,
    output wire                          all_inputs_valid_o
);

    localparam [31:0] K_MAX = COLS * (1 << BANK_BITS);

    genvar r, c;

    // ================================================================
    // Pauli word banks: {z, x}
    // ================================================================
    generate
        for (c = 0; c < COLS; c = c + 1) begin : g_bank
            localparam [COL_BITS-1:0] COL_ID = c;

            reg [2*ROWS-1:0] mem_r [0:(1<<BANK_BITS)-1];
            reg [2*ROWS-1:0] q_r;

            always @(posedge CLK) begin
                if (wr_word_i && (w_index_i[COL_BITS-1:0] == COL_ID))
                    mem_r[w_index_i[COL_BITS +: BANK_BITS]] <=
                        {w_data_i[16 +: ROWS], w_data_i[0 +: ROWS]};
                q_r <= mem_r[rd_addr_i[c*BANK_BITS +: BANK_BITS]];
            end

            assign word_x_o[c*ROWS +: ROWS] = q_r[0    +: ROWS];
            assign word_z_o[c*ROWS +: ROWS] = q_r[ROWS +: ROWS];
        end
    endgenerate

    // ================================================================
    // Bloch table: index = {row, code}, code 01:Z 10:X 11:Y
    // Code 00 (I) is the constant 1.0 inside the PE; writes are ignored.
    // ================================================================
    wire [ROWS-1:0] row_valid_w;

    generate
        for (r = 0; r < ROWS; r = r + 1) begin : g_t
            reg [DATA_W-1:0] z_r;
            reg [DATA_W-1:0] x_r;
            reg [DATA_W-1:0] y_r;
            reg              valid_z_r;
            reg              valid_x_r;
            reg              valid_y_r;

            wire wr_row_w = wr_t_i &&
                            (w_index_i[COL_BITS+BANK_BITS-1:2] == r);

            always @(posedge CLK or negedge RST) begin
                if (!RST) begin
                    z_r       <= {DATA_W{1'b0}};
                    x_r       <= {DATA_W{1'b0}};
                    y_r       <= {DATA_W{1'b0}};
                    valid_z_r <= 1'b0;
                    valid_x_r <= 1'b0;
                    valid_y_r <= 1'b0;
                end else begin
                    if (clear_valid_i) begin
                        valid_z_r <= 1'b0;
                        valid_x_r <= 1'b0;
                        valid_y_r <= 1'b0;
                    end
                    if (wr_row_w && (w_index_i[1:0] == 2'b01)) begin
                        z_r       <= w_data_i[DATA_W-1:0];
                        valid_z_r <= 1'b1;
                    end
                    if (wr_row_w && (w_index_i[1:0] == 2'b10)) begin
                        x_r       <= w_data_i[DATA_W-1:0];
                        valid_x_r <= 1'b1;
                    end
                    if (wr_row_w && (w_index_i[1:0] == 2'b11)) begin
                        y_r       <= w_data_i[DATA_W-1:0];
                        valid_y_r <= 1'b1;
                    end
                end
            end

            assign t_z_o[r*DATA_W +: DATA_W] = z_r;
            assign t_x_o[r*DATA_W +: DATA_W] = x_r;
            assign t_y_o[r*DATA_W +: DATA_W] = y_r;
            assign row_valid_w[r] = valid_z_r && valid_x_r && valid_y_r;
        end
    endgenerate

    // ================================================================
    // K register. 0 or > K_MAX is invalid and blocks START.
    // ================================================================
    reg [COL_BITS+BANK_BITS:0] k_r;
    reg                        valid_k_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            k_r       <= {(COL_BITS+BANK_BITS+1){1'b0}};
            valid_k_r <= 1'b0;
        end else if (wr_k_i) begin
            k_r       <= w_data_i[COL_BITS+BANK_BITS:0];
            valid_k_r <= (w_data_i != 32'b0) && (w_data_i <= K_MAX);
        end
    end

    assign k_o                = k_r;
    assign all_inputs_valid_o = (&row_valid_w) && valid_k_r;

endmodule
