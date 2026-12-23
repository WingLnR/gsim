`timescale 1ns/1ps

// ====================================================================
// Write address map (word address)
//   0x000 - 0x0FF : Pauli word j   data[3:0] = x, data[19:16] = z
//   0x100 - 0x10F : Bloch table    addr[3:2] = qubit, addr[1:0] = code
//                                  01:Z  10:X  11:Y  (00:I is ignored)
//   0x110         : K              number of Pauli words, 1..256
//   0x111         : LOAD           data[0] = 1
//   0x112         : START          data[0] = 1, data[1] = ACCUM
//   0x113         : STOP           data[0] = 1
//
// Read address map
//   0x000 - 0x0FF : e_in[j]        sign-extended to 32 bits
//   0x100         : READ_READY     data[0]
//
// Pauli words, Bloch table and K are accepted only in LOAD state.
// The map is fixed for a 4x4 array with 64 words per column.
// ====================================================================
module SA_Arbiter #(
    parameter DATA_W      = 16,
    parameter COLS        = 4,
    parameter COL_BITS    = 2,
    parameter BANK_BITS   = 6,
    parameter W_ADDR_BITS = 9,
    parameter R_ADDR_BITS = 9
)(
    input  wire                          CLK,
    input  wire                          RST,

    // Core write channel
    input  wire                          w_addr_valid_i,
    input  wire [31:0]                   w_data_i,
    input  wire [W_ADDR_BITS-1:0]        w_addr_i,

    // Core read channel
    input  wire                          r_addr_valid_i,
    input  wire [R_ADDR_BITS-1:0]        r_addr_i,
    output reg  [31:0]                   r_data_o,

    // Toward SA_Input_Memory
    output wire [31:0]                   input_mem_w_data_o,
    output wire [COL_BITS+BANK_BITS-1:0] input_mem_w_index_o,
    output wire                          wr_word_o,
    output wire                          wr_t_o,
    output wire                          wr_k_o,

    // Toward / from SA_FSM_CTRL
    output wire                          arbiter_load_o,
    output wire                          arbiter_start_o,
    output wire                          arbiter_accum_o,
    output wire                          arbiter_stop_o,
    input  wire                          LOAD_ready_i,
    input  wire                          READ_ready_i,

    // Toward / from SA_Output_Memory
    output wire [BANK_BITS-1:0]          output_mem_rd_addr_o,
    input  wire [COLS*DATA_W-1:0]        output_mem_r_data_i
);

    // ================================================================
    // Address map
    // ================================================================
    localparam [W_ADDR_BITS-1:0] K_BASE_ADDR          = 9'h110;
    localparam [W_ADDR_BITS-1:0] LOAD_BASE_ADDR       = 9'h111;
    localparam [W_ADDR_BITS-1:0] START_BASE_ADDR      = 9'h112;
    localparam [W_ADDR_BITS-1:0] STOP_BASE_ADDR       = 9'h113;

    localparam [R_ADDR_BITS-1:0] READ_READY_BASE_ADDR = 9'h100;

    // ================================================================
    // Write address decode
    // ================================================================
    wire data_write_w = w_addr_valid_i && LOAD_ready_i;

    assign input_mem_w_data_o  = w_data_i;
    assign input_mem_w_index_o = w_addr_i[COL_BITS+BANK_BITS-1:0];

    assign wr_word_o = data_write_w && !w_addr_i[8];
    assign wr_t_o    = data_write_w && (w_addr_i[8:4] == 5'h10);
    assign wr_k_o    = data_write_w && (w_addr_i == K_BASE_ADDR);

    // ================================================================
    // Controller command decode
    // ================================================================
    assign arbiter_load_o  = w_addr_valid_i &&
                             (w_addr_i == LOAD_BASE_ADDR) && w_data_i[0];

    assign arbiter_start_o = w_addr_valid_i &&
                             (w_addr_i == START_BASE_ADDR) && w_data_i[0];

    assign arbiter_accum_o = w_data_i[1];

    assign arbiter_stop_o  = w_addr_valid_i &&
                             (w_addr_i == STOP_BASE_ADDR) && w_data_i[0];

    // ================================================================
    // Read pipeline, same protocol as the H_Arbiter template:
    //   edge 1: request sampled, output memory bank read
    //   edge 2: r_data_o updated
    // ================================================================
    reg                   r_addr_valid_r;
    reg [R_ADDR_BITS-1:0] r_addr_r;

    assign output_mem_rd_addr_o = r_addr_i[COL_BITS +: BANK_BITS];

    wire [DATA_W-1:0] e_sel_w =
            output_mem_r_data_i[r_addr_r[COL_BITS-1:0]*DATA_W +: DATA_W];

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            r_addr_valid_r <= 1'b0;
            r_addr_r       <= {R_ADDR_BITS{1'b0}};
        end else begin
            r_addr_valid_r <= r_addr_valid_i;
            r_addr_r       <= r_addr_i;
        end
    end

    always @(posedge CLK or negedge RST) begin
        if (!RST)
            r_data_o <= 32'b0;
        else if (r_addr_valid_r && !r_addr_r[8])
            r_data_o <= {{(32-DATA_W+1){e_sel_w[DATA_W-1]}}, e_sel_w[DATA_W-2:0]};
        else if (r_addr_valid_r && (r_addr_r == READ_READY_BASE_ADDR))
            r_data_o <= {31'b0, READ_ready_i};
        else
            r_data_o <= 32'b0;
    end

endmodule
