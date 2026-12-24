`timescale 1ns/1ps

// ====================================================================
// Output memory: one bank per PE, word = {res_y, res_x}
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
        for (k = 0; k < 5; k = k + 1) begin : g_mem
            reg [2*DATA_W-1:0] mem_r [0:(4<<CNT_W)-1];
            reg [2*DATA_W-1:0] q_r;

            always @(posedge CLK) begin
                if (write_enable_i && wr_en_i[k])
                    mem_r[{bank_i, wr_addr_i[k*(CNT_W+1) +: CNT_W+1]}] <=
                        {wr_y_i[k*DATA_W +: DATA_W], wr_x_i[k*DATA_W +: DATA_W]};
                if (read_enable_i)
                    q_r <= mem_r[rd_addr_i];
            end

            assign rd_x_o[k*DATA_W +: DATA_W] = q_r[0      +: DATA_W];
            assign rd_y_o[k*DATA_W +: DATA_W] = q_r[DATA_W +: DATA_W];
        end
    endgenerate

endmodule
