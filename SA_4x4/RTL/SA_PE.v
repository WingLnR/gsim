`timescale 1ns/1ps

// ====================================================================
// Processing Element
//
//   West  -> East : Bloch table {z, x, y} of this row's qubit
//   North -> South: valid, x bits, z bits, partial product
//
//   p_o = p_i * T_q[x_i[0], z_i[0]]        (1 cycle)
//
// Bit 0 of x_i / z_i always belongs to this row. The remaining bits are
// shifted by one before going south, so every PE is identical.
// ====================================================================
module SA_PE #(
    parameter DATA_W = 16,
    parameter FRAC_W = 14,
    parameter ROWS   = 4
)(
    input  wire                     CLK,
    input  wire                     RST,

    // West
    input  wire                     t_valid_i,
    input  wire signed [DATA_W-1:0] t_z_i,
    input  wire signed [DATA_W-1:0] t_x_i,
    input  wire signed [DATA_W-1:0] t_y_i,

    // East
    output wire                     t_valid_o,
    output wire signed [DATA_W-1:0] t_z_o,
    output wire signed [DATA_W-1:0] t_x_o,
    output wire signed [DATA_W-1:0] t_y_o,

    // North
    input  wire                     valid_i,
    input  wire [ROWS-1:0]          x_i,
    input  wire [ROWS-1:0]          z_i,
    input  wire signed [DATA_W-1:0] p_i,

    // South
    output wire                     valid_o,
    output wire [ROWS-1:0]          x_o,
    output wire [ROWS-1:0]          z_o,
    output wire signed [DATA_W-1:0] p_o
);

    localparam signed [DATA_W-1:0]   ONE   = {{(DATA_W-1){1'b0}}, 1'b1} << FRAC_W;
    localparam signed [2*DATA_W-1:0] ROUND = {{(2*DATA_W-1){1'b0}}, 1'b1} << (FRAC_W-1);

    // ================================================================
    // Stationary Bloch table (also the west -> east pipeline)
    // ================================================================
    reg                     t_valid_r;
    reg signed [DATA_W-1:0] t_z_r;
    reg signed [DATA_W-1:0] t_x_r;
    reg signed [DATA_W-1:0] t_y_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            t_valid_r <= 1'b0;
            t_z_r     <= {DATA_W{1'b0}};
            t_x_r     <= {DATA_W{1'b0}};
            t_y_r     <= {DATA_W{1'b0}};
        end else begin
            t_valid_r <= t_valid_i;
            if (t_valid_i) begin
                t_z_r <= t_z_i;
                t_x_r <= t_x_i;
                t_y_r <= t_y_i;
            end
        end
    end

    // ================================================================
    // T_q lookup: {x,z} = 00:I  01:Z  10:X  11:Y
    // ================================================================
    reg signed [DATA_W-1:0] t_sel_w;

    always @(*) begin
        case ({x_i[0], z_i[0]})
            2'b00:   t_sel_w = ONE;
            2'b01:   t_sel_w = t_z_r;
            2'b10:   t_sel_w = t_x_r;
            default: t_sel_w = t_y_r;
        endcase
    end

    // ================================================================
    // Multiply, round to nearest, back to FRAC_W fraction bits
    // |T| <= 1 and |p| <= 1, so the result never overflows.
    // ================================================================
    wire signed [2*DATA_W-1:0] mul_w     = p_i * t_sel_w;
    wire signed [2*DATA_W-1:0] rounded_w = (mul_w + ROUND) >>> FRAC_W;

    reg                     valid_r;
    reg [ROWS-1:0]          x_r;
    reg [ROWS-1:0]          z_r;
    reg signed [DATA_W-1:0] p_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            valid_r <= 1'b0;
            x_r     <= {ROWS{1'b0}};
            z_r     <= {ROWS{1'b0}};
            p_r     <= {DATA_W{1'b0}};
        end else begin
            valid_r <= valid_i;
            if (valid_i) begin
                x_r <= x_i >> 1;
                z_r <= z_i >> 1;
                p_r <= rounded_w[DATA_W-1:0];
            end
        end
    end

    assign t_valid_o = t_valid_r;
    assign t_z_o     = t_z_r;
    assign t_x_o     = t_x_r;
    assign t_y_o     = t_y_r;

    assign valid_o   = valid_r;
    assign x_o       = x_r;
    assign z_o       = z_r;
    assign p_o       = p_r;

endmodule
