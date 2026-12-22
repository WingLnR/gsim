`timescale 1ns/1ps

// ====================================================================
// Output memory: COLS banks, e_in[j] in bank j % COLS (sync read)
// ====================================================================
module SA_Output_Memory #(
    parameter DATA_W    = 16,
    parameter COLS      = 4,
    parameter BANK_BITS = 6
)(
    input  wire                      CLK,

    // From SA_Datapath
    input  wire [COLS-1:0]           wr_en_i,
    input  wire [COLS*BANK_BITS-1:0] wr_addr_i,
    input  wire [COLS*DATA_W-1:0]    wr_data_i,

    // Read port: Core read in READ state, accumulate pass otherwise
    input  wire                      core_read_i,
    input  wire [BANK_BITS-1:0]      core_rd_addr_i,
    input  wire [COLS*BANK_BITS-1:0] dp_rd_addr_i,
    output wire [COLS*DATA_W-1:0]    rd_data_o
);

    genvar c;
    generate
        for (c = 0; c < COLS; c = c + 1) begin : g_bank
            reg [DATA_W-1:0] mem_r [0:(1<<BANK_BITS)-1];
            reg [DATA_W-1:0] q_r;

            wire [BANK_BITS-1:0] rd_addr_w =
                    core_read_i ? core_rd_addr_i
                                : dp_rd_addr_i[c*BANK_BITS +: BANK_BITS];

            always @(posedge CLK) begin
                if (wr_en_i[c])
                    mem_r[wr_addr_i[c*BANK_BITS +: BANK_BITS]] <=
                        wr_data_i[c*DATA_W +: DATA_W];
                q_r <= mem_r[rd_addr_w];
            end

            assign rd_data_o[c*DATA_W +: DATA_W] = q_r;
        end
    endgenerate

endmodule
