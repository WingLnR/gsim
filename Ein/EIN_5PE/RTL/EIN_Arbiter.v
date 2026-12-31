`timescale 1ns/1ps

// ====================================================================
// Write address map (word address, 9 bits)
//   0x000 + 8*q + sel : table of qubit q, see EIN_Input_Memory
//   0x100             : N       number of qubits, 2..10
//   0x101             : LOAD    data[0] = 1
//   0x102             : START   data[0] = 1, data[1] = EXT, data[2] = BANK
//   0x103             : STOP    data[0] = 1
//
// Read address map (word address, 12 bits)
//   0x000 - 0x7FF     : result  {0, bank, q[3:0], index[4:0], y}
//                       y = 0: string closed with X, y = 1: with Y
//                       q = 1..9: PE (q-1)%5, role (q > 5)
//   0x800 + 8*q + sel : table of qubit q, sel 0..4
//   0xC00             : READ_READY   data[0]
//
// Tables and N are accepted only in LOAD state.
// Data is sign-extended to 32 bits.
// ====================================================================
module EIN_Arbiter #(
    parameter DATA_W      = 32,
    parameter NQ          = 10,
    parameter CNT_W       = 5,
    parameter W_ADDR_BITS = 9,
    parameter R_ADDR_BITS = 12
)(
    input  wire                   CLK,
    input  wire                   RST,

    // Core write channel
    input  wire                   w_addr_valid_i,
    input  wire [31:0]            w_data_i,
    input  wire [W_ADDR_BITS-1:0] w_addr_i,

    // Core read channel
    input  wire                   r_addr_valid_i,
    input  wire [R_ADDR_BITS-1:0] r_addr_i,
    output reg  [31:0]            r_data_o,

    // Toward EIN_Input_Memory
    output wire [31:0]            input_mem_w_data_o,
    output wire [6:0]             input_mem_w_index_o,
    output wire                   wr_t_o,
    output wire                   wr_n_o,

    // From EIN_Input_Memory
    input  wire [NQ*DATA_W-1:0]   input_mem_open_x_i,
    input  wire [NQ*DATA_W-1:0]   input_mem_open_y_i,
    input  wire [NQ*DATA_W-1:0]   input_mem_close_x_i,
    input  wire [NQ*DATA_W-1:0]   input_mem_close_y_i,
    input  wire [NQ*DATA_W-1:0]   input_mem_pass_i,
    input  wire [3:0]             input_mem_n_i,
    input  wire                   input_mem_all_valid_i,

    // Toward EIN_Datapath
    output wire [NQ*DATA_W-1:0]   datapath_open_x_o,
    output wire [NQ*DATA_W-1:0]   datapath_open_y_o,
    output wire [NQ*DATA_W-1:0]   datapath_close_x_o,
    output wire [NQ*DATA_W-1:0]   datapath_close_y_o,
    output wire [NQ*DATA_W-1:0]   datapath_pass_o,
    output wire [3:0]             datapath_n_o,
    output wire                   datapath_ext_o,
    output wire                   datapath_bank_o,
    output wire                   all_inputs_valid_o,

    // Toward EIN_FSM_CTRL
    output wire                   arbiter_load_o,
    output wire                   arbiter_start_o,
    output wire                   arbiter_stop_o,

    // From EIN_FSM_CTRL
    input  wire                   LOAD_ready_i,
    input  wire                   READ_ready_i,

    // From EIN_Datapath
    input  wire                   datapath_bank_i,
    input  wire [4:0]             datapath_res_valid_i,
    input  wire [5*(CNT_W+1)-1:0] datapath_res_addr_i,
    input  wire [5*DATA_W-1:0]    datapath_res_x_i,
    input  wire [5*DATA_W-1:0]    datapath_res_y_i,

    // Toward EIN_Output_Memory
    output wire                   output_mem_bank_o,
    output wire [4:0]             output_mem_wr_en_o,
    output wire [5*(CNT_W+1)-1:0] output_mem_wr_addr_o,
    output wire [5*DATA_W-1:0]    output_mem_x_o,
    output wire [5*DATA_W-1:0]    output_mem_y_o,
    output wire                   output_mem_read_enable_o,
    output wire [CNT_W+1:0]       output_mem_rd_addr_o,

    // From EIN_Output_Memory
    input  wire [5*DATA_W-1:0]    output_mem_r_x_i,
    input  wire [5*DATA_W-1:0]    output_mem_r_y_i
);

    localparam [W_ADDR_BITS-1:0] N_BASE_ADDR          = 9'h100;
    localparam [W_ADDR_BITS-1:0] LOAD_BASE_ADDR       = 9'h101;
    localparam [W_ADDR_BITS-1:0] START_BASE_ADDR      = 9'h102;
    localparam [W_ADDR_BITS-1:0] STOP_BASE_ADDR       = 9'h103;

    localparam [R_ADDR_BITS-1:0] READ_READY_BASE_ADDR = 12'hC00;

    // ================================================================
    // Write address decode
    // ================================================================
    wire data_write_w = w_addr_valid_i && LOAD_ready_i;

    assign input_mem_w_data_o  = w_data_i;
    assign input_mem_w_index_o = w_addr_i[6:0];

    assign wr_t_o = data_write_w && (w_addr_i[8:7] == 2'b00);
    assign wr_n_o = data_write_w && (w_addr_i == N_BASE_ADDR);

    // ================================================================
    // Controller command decode
    // ================================================================
    assign arbiter_load_o  = w_addr_valid_i &&
                             (w_addr_i == LOAD_BASE_ADDR) && w_data_i[0];
    assign arbiter_start_o = w_addr_valid_i &&
                             (w_addr_i == START_BASE_ADDR) && w_data_i[0];
    assign arbiter_stop_o  = w_addr_valid_i &&
                             (w_addr_i == STOP_BASE_ADDR) && w_data_i[0];

    // START options, latched by EIN_Datapath
    assign datapath_ext_o  = w_data_i[1];
    assign datapath_bank_o = w_data_i[2];

    // ================================================================
    // Input Memory -> Arbiter -> Datapath
    // ================================================================
    assign datapath_open_x_o  = input_mem_open_x_i;
    assign datapath_open_y_o  = input_mem_open_y_i;
    assign datapath_close_x_o = input_mem_close_x_i;
    assign datapath_close_y_o = input_mem_close_y_i;
    assign datapath_pass_o    = input_mem_pass_i;
    assign datapath_n_o       = input_mem_n_i;

    assign all_inputs_valid_o = input_mem_all_valid_i;

    // ================================================================
    // Datapath -> Arbiter -> Output Memory
    // ================================================================
    assign output_mem_bank_o    = datapath_bank_i;
    assign output_mem_wr_en_o   = datapath_res_valid_i;
    assign output_mem_wr_addr_o = datapath_res_addr_i;
    assign output_mem_x_o       = datapath_res_x_i;
    assign output_mem_y_o       = datapath_res_y_i;

    // ================================================================
    // Read pipeline, same protocol as the template arbiter:
    //   edge 1: request sampled, output memory read
    //   edge 2: r_data_o updated
    // ================================================================
    reg                   r_addr_valid_r;
    reg [R_ADDR_BITS-1:0] r_addr_r;

    assign output_mem_read_enable_o = r_addr_valid_i && !r_addr_i[11];

    // {bank, role, index}
    assign output_mem_rd_addr_o = {r_addr_i[10], (r_addr_i[9:6] > 4'd5),
                                   r_addr_i[CNT_W:1]};

    wire       is_result_w = !r_addr_r[11];
    wire [3:0] q_w         = is_result_w ? r_addr_r[9:6] : r_addr_r[6:3];

    reg [DATA_W-1:0] data_w;
    integer k;

    always @(*) begin
        data_w = {DATA_W{1'b0}};
        for (k = 0; k < NQ; k = k + 1) begin
            if (q_w == k) begin
                if (is_result_w) begin
                    // Qubit k was served by PE index (k-1) % 5; qubit 0 has no result
                    if (k != 0)
                        data_w = r_addr_r[0] ? output_mem_r_y_i[((k+4)%5)*DATA_W +: DATA_W]
                                             : output_mem_r_x_i[((k+4)%5)*DATA_W +: DATA_W];
                end
                else
                    case (r_addr_r[2:0])
                        3'd0:    data_w = input_mem_open_x_i [k*DATA_W +: DATA_W];
                        3'd1:    data_w = input_mem_open_y_i [k*DATA_W +: DATA_W];
                        3'd2:    data_w = input_mem_close_x_i[k*DATA_W +: DATA_W];
                        3'd3:    data_w = input_mem_close_y_i[k*DATA_W +: DATA_W];
                        3'd4:    data_w = input_mem_pass_i [k*DATA_W +: DATA_W];
                        default: data_w = {DATA_W{1'b0}};
                    endcase
            end
        end
    end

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
        else if (!r_addr_valid_r)
            r_data_o <= 32'b0;
        else if (r_addr_r == READ_READY_BASE_ADDR)
            r_data_o <= {31'b0, READ_ready_i};
        else if (r_addr_r[11:10] != 2'b11)
            r_data_o <= {{(32-DATA_W+1){data_w[DATA_W-1]}}, data_w[DATA_W-2:0]};
        else
            r_data_o <= 32'b0;
    end

endmodule
