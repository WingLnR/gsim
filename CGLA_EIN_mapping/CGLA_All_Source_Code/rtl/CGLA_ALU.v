`timescale 1ns/1ps

module CGLA_ALU (
    input  wire [31:0] S1_i,
    input  wire [31:0] S2_i,
    input  wire [3:0]  ALU_OP_i,
    output reg  [31:0] result_o
);
    always @(*) begin
        case (ALU_OP_i)
            4'h0: result_o = S1_i;
            4'h1: result_o = S1_i + S2_i;
            4'h2: result_o = S1_i - S2_i;
            4'h3: result_o = S1_i + 32'd1;
            4'h4: result_o = S1_i - 32'd1;
            4'h5: result_o = S1_i & S2_i;
            4'h6: result_o = S1_i | S2_i;
            4'h7: result_o = ~S1_i;
            4'h8: result_o = S1_i ^ S2_i;
            4'h9: result_o = ~(S1_i & S2_i);
            4'hA: result_o = ~(S1_i | S2_i);
            4'hB: result_o = ~(S1_i ^ S2_i);
            default: result_o = 32'h0000_0000;
        endcase
    end
endmodule
