`timescale 1ns/1ps

// ====================================================================
// Processing Element of the 5-PE ring
//
// One PE serves two qubits, one after the other:
//   role 0 : qubit j       (first trip of S through the array)
//   role 1 : qubit j + 5   (second trip, S comes back through the FIFO)
//
// For every S received, three products in one cycle:
//   res_x = S * close_x     -> finished string ending with X
//   res_y = S * close_y     -> finished string ending with Y
//   s_o   = S * pass        -> unfinished string, goes to the right
//
// After the last S of a role, the PE sends open_x and open_y of its
// qubit, then switches to role 1. If its qubit is the last one (n-1),
// nothing is sent to the right and nothing is opened.
//
// Table bus: {pass, close_y, close_x, open_y, open_x}
// ====================================================================
module EIN_PE #(
    parameter DATA_W = 32,
    parameter FRAC_W = 30,
    parameter CNT_W  = 5
)(
    input  wire                     CLK,
    input  wire                     RST,
    input  wire                     clear_i,      // start pulse

    input  wire [5*DATA_W-1:0]      table0_i,     // qubit of role 0
    input  wire [5*DATA_W-1:0]      table1_i,     // qubit of role 1
    input  wire                     end0_i,       // role 0 is qubit n-1
    input  wire                     end1_i,       // role 1 is qubit n-1

    // From the left
    input  wire                     s_valid_i,
    input  wire                     s_last_i,
    input  wire signed [DATA_W-1:0] s_i,

    // To the right
    output wire                     s_valid_o,
    output wire                     s_last_o,
    output wire signed [DATA_W-1:0] s_o,

    // To the result bank, address = {role, index of S}
    output wire                     res_valid_o,
    output wire [CNT_W:0]           res_addr_o,
    output wire signed [DATA_W-1:0] res_x_o,
    output wire signed [DATA_W-1:0] res_y_o,

    // Last result of the whole run is being written
    output wire                     done_o
);

    localparam [1:0] OPEN_NONE = 2'd0;
    localparam [1:0] OPEN_X    = 2'd1;
    localparam [1:0] OPEN_Y    = 2'd2;

    localparam signed [2*DATA_W-1:0] ROUND = {{(2*DATA_W-1){1'b0}}, 1'b1} << (FRAC_W-1);

    // ================================================================
    // Role and table select
    // ================================================================
    reg role_r;

    wire [5*DATA_W-1:0] table_w = role_r ? table1_i : table0_i;
    wire                end_w   = role_r ? end1_i   : end0_i;

    wire signed [DATA_W-1:0] open_x_w  = table_w[0*DATA_W +: DATA_W];
    wire signed [DATA_W-1:0] open_y_w  = table_w[1*DATA_W +: DATA_W];
    wire signed [DATA_W-1:0] close_x_w = table_w[2*DATA_W +: DATA_W];
    wire signed [DATA_W-1:0] close_y_w = table_w[3*DATA_W +: DATA_W];
    wire signed [DATA_W-1:0] pass_w    = table_w[4*DATA_W +: DATA_W];

    // ================================================================
    // Three multipliers, round to nearest
    // ================================================================
    wire signed [2*DATA_W-1:0] mul_x_w = s_i * close_x_w;
    wire signed [2*DATA_W-1:0] mul_y_w = s_i * close_y_w;
    wire signed [2*DATA_W-1:0] mul_p_w = s_i * pass_w;

    wire signed [2*DATA_W-1:0] rnd_x_w = (mul_x_w + ROUND) >>> FRAC_W;
    wire signed [2*DATA_W-1:0] rnd_y_w = (mul_y_w + ROUND) >>> FRAC_W;
    wire signed [2*DATA_W-1:0] rnd_p_w = (mul_p_w + ROUND) >>> FRAC_W;

    // ================================================================
    // Link to the right, own openings, role switch
    // ================================================================
    reg [1:0]               open_r;
    reg                     s_valid_r;
    reg                     s_last_r;
    reg signed [DATA_W-1:0] s_r;
    reg [CNT_W-1:0]         cnt_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            role_r    <= 1'b0;
            open_r    <= OPEN_NONE;
            s_valid_r <= 1'b0;
            s_last_r  <= 1'b0;
            s_r       <= {DATA_W{1'b0}};
            cnt_r     <= {CNT_W{1'b0}};
        end else if (clear_i) begin
            role_r    <= 1'b0;
            open_r    <= OPEN_NONE;
            s_valid_r <= 1'b0;
            s_last_r  <= 1'b0;
            cnt_r     <= {CNT_W{1'b0}};
        end else if (s_valid_i) begin
            cnt_r     <= cnt_r + 1'b1;
            s_valid_r <= !end_w;
            s_last_r  <= 1'b0;
            s_r       <= rnd_p_w[DATA_W-1:0];
            if (s_last_i && !end_w)
                open_r <= OPEN_X;
        end else begin
            case (open_r)
                OPEN_X: begin
                    open_r    <= OPEN_Y;
                    s_valid_r <= 1'b1;
                    s_last_r  <= 1'b0;
                    s_r       <= open_x_w;
                end
                OPEN_Y: begin
                    open_r    <= OPEN_NONE;
                    s_valid_r <= 1'b1;
                    s_last_r  <= 1'b1;
                    s_r       <= open_y_w;
                    role_r    <= 1'b1;
                    cnt_r     <= {CNT_W{1'b0}};
                end
                default: begin
                    s_valid_r <= 1'b0;
                    s_last_r  <= 1'b0;
                end
            endcase
        end
    end

    // ================================================================
    // Finished strings
    // ================================================================
    reg                     res_valid_r;
    reg [CNT_W:0]           res_addr_r;
    reg signed [DATA_W-1:0] res_x_r;
    reg signed [DATA_W-1:0] res_y_r;
    reg                     done_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            res_valid_r <= 1'b0;
            res_addr_r  <= {(CNT_W+1){1'b0}};
            res_x_r     <= {DATA_W{1'b0}};
            res_y_r     <= {DATA_W{1'b0}};
            done_r      <= 1'b0;
        end else if (clear_i) begin
            res_valid_r <= 1'b0;
            done_r      <= 1'b0;
        end else begin
            res_valid_r <= s_valid_i;
            done_r      <= s_valid_i && s_last_i && end_w;
            if (s_valid_i) begin
                res_addr_r <= {role_r, cnt_r};
                res_x_r    <= rnd_x_w[DATA_W-1:0];
                res_y_r    <= rnd_y_w[DATA_W-1:0];
            end
        end
    end

    assign s_valid_o   = s_valid_r;
    assign s_last_o    = s_last_r;
    assign s_o         = s_r;
    assign res_valid_o = res_valid_r;
    assign res_addr_o  = res_addr_r;
    assign res_x_o     = res_x_r;
    assign res_y_o     = res_y_r;
    assign done_o      = done_r;

endmodule
