`timescale 1ns/1ps

// ====================================================================
// Datapath = input skew + SA_PEA + output collection
//
// Word j goes to column j % COLS, bank address j / COLS.
// Column c starts c cycles after column 0; row r receives its Bloch
// table r cycles after row 0. Table and data therefore meet in every PE
// without a separate table-load phase.
//
// Timing, t = cycle in which column 0 issues a bank read:
//   t+c           column c issues the same bank read
//   t+c+1         word enters row 0
//   t+c+1+ROWS    product leaves the last row, written to output memory
// ====================================================================
module SA_Datapath #(
    parameter DATA_W    = 16,
    parameter FRAC_W    = 14,
    parameter ROWS      = 4,
    parameter COLS      = 4,
    parameter COL_BITS  = 2,
    parameter BANK_BITS = 6
)(
    input  wire                          CLK,
    input  wire                          RST,

    // From / toward SA_FSM_CTRL
    input  wire                          start_i,
    input  wire                          accum_i,
    output wire                          done_o,

    // From SA_Input_Memory
    input  wire [COL_BITS+BANK_BITS:0]   k_i,
    input  wire [ROWS*DATA_W-1:0]        t_z_i,
    input  wire [ROWS*DATA_W-1:0]        t_x_i,
    input  wire [ROWS*DATA_W-1:0]        t_y_i,

    // Bank read, shared by input and output memory (1-cycle latency)
    output wire [COLS*BANK_BITS-1:0]     rd_addr_o,
    input  wire [COLS*ROWS-1:0]          word_x_i,
    input  wire [COLS*ROWS-1:0]          word_z_i,
    input  wire [COLS*DATA_W-1:0]        prev_e_i,

    // Toward SA_Output_Memory
    output wire [COLS-1:0]               wr_en_o,
    output wire [COLS*BANK_BITS-1:0]     wr_addr_o,
    output wire [COLS*DATA_W-1:0]        wr_data_o
);

    localparam [DATA_W-1:0] ONE      = {{(DATA_W-1){1'b0}}, 1'b1} << FRAC_W;
    localparam              DONE_LAT = COLS + ROWS;

    // ================================================================
    // Beat generator for column 0
    // ================================================================
    reg                 run_r;
    reg                 first_r;
    reg                 accum_r;
    reg [BANK_BITS-1:0] beat_r;

    // last beat = (K-1) / COLS
    wire [COL_BITS+BANK_BITS:0] k_minus_1_w = k_i - 1'b1;
    wire [BANK_BITS-1:0]        last_beat_w = k_minus_1_w[COL_BITS +: BANK_BITS];
    wire                        last_w      = run_r && (beat_r == last_beat_w);

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            run_r   <= 1'b0;
            first_r <= 1'b0;
            accum_r <= 1'b0;
            beat_r  <= {BANK_BITS{1'b0}};
        end else begin
            first_r <= start_i;
            if (start_i) begin
                run_r   <= 1'b1;
                accum_r <= accum_i;
                beat_r  <= {BANK_BITS{1'b0}};
            end else if (last_w) begin
                run_r   <= 1'b0;
            end else if (run_r) begin
                beat_r  <= beat_r + 1'b1;
            end
        end
    end

    // ================================================================
    // Done = last beat delayed until the last column has been written
    // ================================================================
    reg [DONE_LAT-1:0] done_sr_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST)
            done_sr_r <= {DONE_LAT{1'b0}};
        else
            done_sr_r <= {done_sr_r[DONE_LAT-2:0], last_w};
    end

    assign done_o = done_sr_r[DONE_LAT-1];

    // ================================================================
    // Bloch table skew: row r is loaded r cycles after row 0
    // ================================================================
    wire [ROWS-1:0] t_valid_w;

    assign t_valid_w[0] = first_r;

    genvar r, c;
    generate
        for (r = 1; r < ROWS; r = r + 1) begin : g_t_skew
            reg t_valid_r;
            always @(posedge CLK or negedge RST) begin
                if (!RST) t_valid_r <= 1'b0;
                else      t_valid_r <= t_valid_w[r-1];
            end
            assign t_valid_w[r] = t_valid_r;
        end
    endgenerate

    // ================================================================
    // Per-column feeder: skewed bank address, valid and write address
    // ================================================================
    wire                   col_run_w  [0:COLS-1];
    wire [BANK_BITS-1:0]   col_addr_w [0:COLS-1];
    wire [COLS-1:0]        pea_valid_i_w;
    wire [COLS*DATA_W-1:0] pea_p_i_w;
    wire [COLS-1:0]        pea_valid_o_w;

    assign wr_en_o = pea_valid_o_w;

    generate
        for (c = 0; c < COLS; c = c + 1) begin : g_col
            localparam [COL_BITS-1:0] COL_ID = c;

            if (c == 0) begin : g_first
                assign col_run_w[c]  = run_r;
                assign col_addr_w[c] = beat_r;
            end else begin : g_next
                reg                 run_d_r;
                reg [BANK_BITS-1:0] addr_d_r;
                always @(posedge CLK or negedge RST) begin
                    if (!RST) begin
                        run_d_r  <= 1'b0;
                        addr_d_r <= {BANK_BITS{1'b0}};
                    end else begin
                        run_d_r  <= col_run_w[c-1];
                        addr_d_r <= col_addr_w[c-1];
                    end
                end
                assign col_run_w[c]  = run_d_r;
                assign col_addr_w[c] = addr_d_r;
            end

            assign rd_addr_o[c*BANK_BITS +: BANK_BITS] = col_addr_w[c];

            // Word index j = {bank address, column}; drop j >= K
            reg valid_r;
            always @(posedge CLK or negedge RST) begin
                if (!RST)
                    valid_r <= 1'b0;
                else
                    valid_r <= col_run_w[c] &&
                               ({1'b0, col_addr_w[c], COL_ID} < k_i);
            end
            assign pea_valid_i_w[c] = valid_r;

            // First pass starts from 1.0, an accumulate pass from e_in[j]
            assign pea_p_i_w[c*DATA_W +: DATA_W] =
                        accum_r ? prev_e_i[c*DATA_W +: DATA_W] : ONE;

            // Results leave each column in order
            reg [BANK_BITS-1:0] wr_addr_r;
            always @(posedge CLK or negedge RST) begin
                if (!RST)
                    wr_addr_r <= {BANK_BITS{1'b0}};
                else if (start_i)
                    wr_addr_r <= {BANK_BITS{1'b0}};
                else if (pea_valid_o_w[c])
                    wr_addr_r <= wr_addr_r + 1'b1;
            end
            assign wr_addr_o[c*BANK_BITS +: BANK_BITS] = wr_addr_r;
        end
    endgenerate

    SA_PEA #(
        .DATA_W(DATA_W),
        .FRAC_W(FRAC_W),
        .ROWS  (ROWS),
        .COLS  (COLS)
    ) u_SA_PEA (
        .CLK       (CLK),
        .RST       (RST),
        .t_valid_i (t_valid_w),
        .t_z_i     (t_z_i),
        .t_x_i     (t_x_i),
        .t_y_i     (t_y_i),
        .valid_i   (pea_valid_i_w),
        .x_i       (word_x_i),
        .z_i       (word_z_i),
        .p_i       (pea_p_i_w),
        .valid_o   (pea_valid_o_w),
        .p_o       (wr_data_o)
    );

endmodule
