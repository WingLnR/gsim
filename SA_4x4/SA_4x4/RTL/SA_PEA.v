`timescale 1ns/1ps

// ====================================================================
// Processing Element Array: ROWS x COLS PEs, neighbour links only.
//
//   row r = qubit r, column c = one Pauli word stream
//
// Packed ports: element n is at [n*WIDTH +: WIDTH].
// ====================================================================
module SA_PEA #(
    parameter DATA_W = 16,
    parameter FRAC_W = 14,
    parameter ROWS   = 4,
    parameter COLS   = 4
)(
    input  wire                   CLK,
    input  wire                   RST,

    // West edge, one Bloch table per row
    input  wire [ROWS-1:0]        t_valid_i,
    input  wire [ROWS*DATA_W-1:0] t_z_i,
    input  wire [ROWS*DATA_W-1:0] t_x_i,
    input  wire [ROWS*DATA_W-1:0] t_y_i,

    // North edge, one Pauli word per column
    input  wire [COLS-1:0]        valid_i,
    input  wire [COLS*ROWS-1:0]   x_i,
    input  wire [COLS*ROWS-1:0]   z_i,
    input  wire [COLS*DATA_W-1:0] p_i,

    // South edge
    output wire [COLS-1:0]        valid_o,
    output wire [COLS*DATA_W-1:0] p_o
);

    // Horizontal links: (COLS+1) per row
    wire              t_valid_w [0:ROWS*(COLS+1)-1];
    wire [DATA_W-1:0] t_z_w     [0:ROWS*(COLS+1)-1];
    wire [DATA_W-1:0] t_x_w     [0:ROWS*(COLS+1)-1];
    wire [DATA_W-1:0] t_y_w     [0:ROWS*(COLS+1)-1];

    // Vertical links: (ROWS+1) per column
    wire              valid_w   [0:(ROWS+1)*COLS-1];
    wire [ROWS-1:0]   x_w       [0:(ROWS+1)*COLS-1];
    wire [ROWS-1:0]   z_w       [0:(ROWS+1)*COLS-1];
    wire [DATA_W-1:0] p_w       [0:(ROWS+1)*COLS-1];

    genvar r, c;
    generate
        for (r = 0; r < ROWS; r = r + 1) begin : g_west
            assign t_valid_w[r*(COLS+1)] = t_valid_i[r];
            assign t_z_w    [r*(COLS+1)] = t_z_i[r*DATA_W +: DATA_W];
            assign t_x_w    [r*(COLS+1)] = t_x_i[r*DATA_W +: DATA_W];
            assign t_y_w    [r*(COLS+1)] = t_y_i[r*DATA_W +: DATA_W];
        end

        for (c = 0; c < COLS; c = c + 1) begin : g_edge
            assign valid_w[c] = valid_i[c];
            assign x_w    [c] = x_i[c*ROWS +: ROWS];
            assign z_w    [c] = z_i[c*ROWS +: ROWS];
            assign p_w    [c] = p_i[c*DATA_W +: DATA_W];

            assign valid_o[c]                  = valid_w[ROWS*COLS + c];
            assign p_o    [c*DATA_W +: DATA_W] = p_w    [ROWS*COLS + c];
        end

        for (r = 0; r < ROWS; r = r + 1) begin : g_row
            for (c = 0; c < COLS; c = c + 1) begin : g_col
                SA_PE #(
                    .DATA_W(DATA_W),
                    .FRAC_W(FRAC_W),
                    .ROWS  (ROWS)
                ) u_SA_PE (
                    .CLK       (CLK),
                    .RST       (RST),

                    .t_valid_i (t_valid_w[r*(COLS+1) + c]),
                    .t_z_i     (t_z_w    [r*(COLS+1) + c]),
                    .t_x_i     (t_x_w    [r*(COLS+1) + c]),
                    .t_y_i     (t_y_w    [r*(COLS+1) + c]),

                    .t_valid_o (t_valid_w[r*(COLS+1) + c + 1]),
                    .t_z_o     (t_z_w    [r*(COLS+1) + c + 1]),
                    .t_x_o     (t_x_w    [r*(COLS+1) + c + 1]),
                    .t_y_o     (t_y_w    [r*(COLS+1) + c + 1]),

                    .valid_i   (valid_w[r*COLS + c]),
                    .x_i       (x_w    [r*COLS + c]),
                    .z_i       (z_w    [r*COLS + c]),
                    .p_i       (p_w    [r*COLS + c]),

                    .valid_o   (valid_w[(r+1)*COLS + c]),
                    .x_o       (x_w    [(r+1)*COLS + c]),
                    .z_o       (z_w    [(r+1)*COLS + c]),
                    .p_o       (p_w    [(r+1)*COLS + c])
                );
            end
        end
    endgenerate

endmodule
