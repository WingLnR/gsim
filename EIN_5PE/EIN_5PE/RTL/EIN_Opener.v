`timescale 1ns/1ps

// ====================================================================
// Opener of qubit 0. Qubit 0 never closes a string, so it needs no
// multiplier: it only sends open_x, open_y (and pass, if ext_i = 1).
// ====================================================================
module EIN_Opener #(
    parameter DATA_W = 32
)(
    input  wire              CLK,
    input  wire              RST,
    input  wire              start_i,
    input  wire              ext_i,

    input  wire [DATA_W-1:0] open_x_i,
    input  wire [DATA_W-1:0] open_y_i,
    input  wire [DATA_W-1:0] pass_i,

    output reg               s_valid_o,
    output reg               s_last_o,
    output reg  [DATA_W-1:0] s_o
);

    localparam [1:0] OPEN_NONE = 2'd0;
    localparam [1:0] OPEN_X    = 2'd1;
    localparam [1:0] OPEN_Y    = 2'd2;
    localparam [1:0] OPEN_Z    = 2'd3;

    reg [1:0] open_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            open_r    <= OPEN_NONE;
            s_valid_o <= 1'b0;
            s_last_o  <= 1'b0;
            s_o       <= {DATA_W{1'b0}};
        end else if (start_i) begin
            open_r    <= OPEN_X;
            s_valid_o <= 1'b0;
            s_last_o  <= 1'b0;
        end else begin
            s_valid_o <= (open_r != OPEN_NONE);
            s_last_o  <= (open_r == OPEN_Z) || ((open_r == OPEN_Y) && !ext_i);
            case (open_r)
                OPEN_X: begin
                    open_r <= OPEN_Y;
                    s_o    <= open_x_i;
                end
                OPEN_Y: begin
                    open_r <= ext_i ? OPEN_Z : OPEN_NONE;
                    s_o    <= open_y_i;
                end
                OPEN_Z: begin
                    open_r <= OPEN_NONE;
                    s_o    <= pass_i;
                end
                default: open_r <= OPEN_NONE;
            endcase
        end
    end

endmodule
