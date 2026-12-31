`timescale 1ns/1ps

// ====================================================================
// Return FIFO: PE 5 -> PE 1. Read data is available combinationally.
// The schedule needs at most 6 entries, so it can never overflow.
// ====================================================================
module EIN_FIFO #(
    parameter WIDTH = 33,
    parameter ABITS = 3
)(
    input  wire             CLK,
    input  wire             RST,
    input  wire             clear_i,

    input  wire             wr_en_i,
    input  wire [WIDTH-1:0] wr_data_i,

    input  wire             rd_en_i,
    output wire [WIDTH-1:0] rd_data_o,
    output wire             empty_o
);

    reg [WIDTH-1:0] mem_r [0:(1<<ABITS)-1];
    reg [ABITS:0]   wr_ptr_r;
    reg [ABITS:0]   rd_ptr_r;

    assign empty_o   = (wr_ptr_r == rd_ptr_r);
    assign rd_data_o = mem_r[rd_ptr_r[ABITS-1:0]];

    always @(posedge CLK) begin
        if (wr_en_i)
            mem_r[wr_ptr_r[ABITS-1:0]] <= wr_data_i;
    end

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            wr_ptr_r <= {(ABITS+1){1'b0}};
            rd_ptr_r <= {(ABITS+1){1'b0}};
        end else if (clear_i) begin
            wr_ptr_r <= {(ABITS+1){1'b0}};
            rd_ptr_r <= {(ABITS+1){1'b0}};
        end else begin
            if (wr_en_i)             wr_ptr_r <= wr_ptr_r + 1'b1;
            if (rd_en_i && !empty_o) rd_ptr_r <= rd_ptr_r + 1'b1;
        end
    end

endmodule
