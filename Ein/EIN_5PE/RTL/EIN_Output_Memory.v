`timescale 1ns/1ps

// ====================================================================
// Output memory: one EIN_BRAM_Bank per PE, word = {res_y, res_x}
//
//   address = {bank, role, index of S}
//   bank 0: first pass, bank 1: second pass (ring model)
//
// Output memory never drives the Core directly.
// Its data always returns to EIN_Arbiter.
// ====================================================================
module EIN_Output_Memory #(
    parameter DATA_W = 32,
    parameter CNT_W  = 5
)(
    input  wire                   CLK,

    // From EIN_FSM_CTRL: high during EXEC
    input  wire                   write_enable_i,

    // From EIN_Datapath through EIN_Arbiter
    input  wire                   bank_i,
    input  wire [4:0]             wr_en_i,
    input  wire [5*(CNT_W+1)-1:0] wr_addr_i,
    input  wire [5*DATA_W-1:0]    wr_x_i,
    input  wire [5*DATA_W-1:0]    wr_y_i,

    // Read, 1-cycle latency, all banks in parallel
    input  wire                   read_enable_i,
    input  wire [CNT_W+1:0]       rd_addr_i,
    output wire [5*DATA_W-1:0]    rd_x_o,
    output wire [5*DATA_W-1:0]    rd_y_o
);

    genvar k;
    generate
        for (k = 0; k < 5; k = k + 1) begin : g_bank
            wire [2*DATA_W-1:0] read_data_w;

            EIN_BRAM_Bank #(
                .ADDR_BITS(CNT_W + 2),
                .DATA_BITS(2*DATA_W)
            ) u_EIN_BRAM_Bank (
                .CLK            (CLK),

                .write_enable_i (write_enable_i && wr_en_i[k]),
                .write_addr_i   ({bank_i, wr_addr_i[k*(CNT_W+1) +: CNT_W+1]}),
                .write_data_i   ({wr_y_i[k*DATA_W +: DATA_W],
                                  wr_x_i[k*DATA_W +: DATA_W]}),

                .read_enable_i  (read_enable_i),
                .read_addr_i    (rd_addr_i),
                .read_data_o    (read_data_w)
            );

            assign rd_x_o[k*DATA_W +: DATA_W] = read_data_w[0      +: DATA_W];
            assign rd_y_o[k*DATA_W +: DATA_W] = read_data_w[DATA_W +: DATA_W];
        end
    endgenerate

endmodule
