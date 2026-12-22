`timescale 1ns/1ps

module CGLA_Arbiter (
    input  wire         CLK,
    input  wire         RST,

    input  wire         w_valid_i,
    input  wire [31:0]  w_addr_i,
    input  wire [31:0]  w_data_i,
    output wire         w_ready_o,

    input  wire         r_valid_i,
    input  wire [31:0]  r_addr_i,
    output reg  [31:0]  r_data_o,
    output reg          r_data_valid_o,
    output wire         r_ready_o,

    input  wire         idle_i,
    input  wire         load_i,
    input  wire         exec_i,
    input  wire         read_i,
    input  wire [9:0]   current_pc_i,

    output wire         load_cmd_o,
    output wire         start_cmd_o,
    output wire         stop_cmd_o,
    output wire [10:0]  program_word_count_o,

    output wire         imem_write_enable_o,
    output wire [9:0]   imem_write_addr_o,
    output wire [63:0]  imem_write_data_o,

    output reg  [15:0]  ext_mem_write_enable_o,
    output reg  [15:0]  ext_mem_read_enable_o,
    output reg  [159:0] ext_mem_addr_o,
    output reg  [511:0] ext_mem_write_data_o,
    input  wire [511:0] ext_mem_read_data_i
);
    localparam [31:0] CONTROL_ADDR = 32'h0000_0000;
    localparam [31:0] STATUS_ADDR  = 32'h0000_0004;
    localparam [31:0] COUNT_ADDR   = 32'h0000_0008;
    localparam [31:0] PC_ADDR      = 32'h0000_000C;
    localparam [31:0] IMEM_BASE    = 32'h0000_1000;
    localparam [31:0] IMEM_END     = 32'h0000_3000;
    localparam [31:0] PE_MEM_BASE  = 32'h0001_0000;
    localparam [31:0] PE_MEM_END   = 32'h0002_0000;

    reg [10:0] program_word_count_r;
    reg [31:0] imem_low_data_r;
    reg [9:0]  imem_low_word_r;
    reg        imem_low_valid_r;

    wire control_write_w = w_valid_i && (w_addr_i == CONTROL_ADDR);
    assign load_cmd_o  = control_write_w && w_data_i[0];
    assign start_cmd_o = control_write_w && w_data_i[1];
    assign stop_cmd_o  = control_write_w && w_data_i[2];

    assign program_word_count_o = program_word_count_r;

    wire imem_write_range_w = (w_addr_i >= IMEM_BASE) && (w_addr_i < IMEM_END);
    wire [31:0] imem_offset_w = w_addr_i - IMEM_BASE;
    wire [9:0] imem_word_w = imem_offset_w[12:3];
    wire imem_is_high_w = imem_offset_w[2];

    assign imem_write_enable_o = w_valid_i && load_i && imem_write_range_w &&
                                 imem_is_high_w && imem_low_valid_r &&
                                 (imem_low_word_r == imem_word_w);
    assign imem_write_addr_o = imem_word_w;
    assign imem_write_data_o = {w_data_i, imem_low_data_r};

    assign w_ready_o = 1'b1;
    assign r_ready_o = 1'b1;

    integer k;
    reg [3:0] write_pe_id_r;
    reg [3:0] read_pe_id_r;
    reg [9:0] mem_word_addr_r;
    reg [31:0] mem_offset_r;

    always @(*) begin
        ext_mem_write_enable_o = 16'b0;
        ext_mem_read_enable_o  = 16'b0;
        ext_mem_addr_o         = 160'b0;
        ext_mem_write_data_o   = 512'b0;

        for (k = 0; k < 16; k = k + 1) begin
            ext_mem_addr_o[k*10 +: 10] = 10'b0;
            ext_mem_write_data_o[k*32 +: 32] = w_data_i;
        end

        if (w_valid_i && !exec_i && (w_addr_i >= PE_MEM_BASE) && (w_addr_i < PE_MEM_END)) begin
            write_pe_id_r = (w_addr_i - PE_MEM_BASE) >> 12;
            mem_offset_r  = (w_addr_i - PE_MEM_BASE) & 32'h0000_0FFF;
            mem_word_addr_r = mem_offset_r[11:2];
            ext_mem_write_enable_o[write_pe_id_r] = 1'b1;
            ext_mem_addr_o[write_pe_id_r*10 +: 10] = mem_word_addr_r;
        end else begin
            write_pe_id_r = 4'b0;
            mem_offset_r = 32'b0;
            mem_word_addr_r = 10'b0;
        end

        if (r_valid_i && !exec_i && (r_addr_i >= PE_MEM_BASE) && (r_addr_i < PE_MEM_END)) begin
            read_pe_id_r = (r_addr_i - PE_MEM_BASE) >> 12;
            ext_mem_read_enable_o[read_pe_id_r] = 1'b1;
            ext_mem_addr_o[read_pe_id_r*10 +: 10] = ((r_addr_i - PE_MEM_BASE) & 32'h0000_0FFF) >> 2;
        end else begin
            read_pe_id_r = 4'b0;
        end
    end

    function [31:0] select_mem_data;
        input [511:0] bus;
        input [3:0] id;
        begin
            case (id)
                4'd0:  select_mem_data = bus[31:0];
                4'd1:  select_mem_data = bus[63:32];
                4'd2:  select_mem_data = bus[95:64];
                4'd3:  select_mem_data = bus[127:96];
                4'd4:  select_mem_data = bus[159:128];
                4'd5:  select_mem_data = bus[191:160];
                4'd6:  select_mem_data = bus[223:192];
                4'd7:  select_mem_data = bus[255:224];
                4'd8:  select_mem_data = bus[287:256];
                4'd9:  select_mem_data = bus[319:288];
                4'd10: select_mem_data = bus[351:320];
                4'd11: select_mem_data = bus[383:352];
                4'd12: select_mem_data = bus[415:384];
                4'd13: select_mem_data = bus[447:416];
                4'd14: select_mem_data = bus[479:448];
                4'd15: select_mem_data = bus[511:480];
                default: select_mem_data = 32'b0;
            endcase
        end
    endfunction

    reg        read_pending_r;
    reg [31:0] read_addr_r;
    reg [3:0]  read_pe_id_q;
    wire read_is_pe_w = (read_addr_r >= PE_MEM_BASE) && (read_addr_r < PE_MEM_END);

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            program_word_count_r <= 11'b0;
            imem_low_data_r      <= 32'b0;
            imem_low_word_r      <= 10'b0;
            imem_low_valid_r     <= 1'b0;
            read_pending_r       <= 1'b0;
            read_addr_r          <= 32'b0;
            read_pe_id_q         <= 4'b0;
            r_data_o             <= 32'b0;
            r_data_valid_o       <= 1'b0;
        end else begin
            r_data_valid_o <= 1'b0;

            if (w_valid_i && !exec_i && (w_addr_i == COUNT_ADDR))
                program_word_count_r <= w_data_i[10:0];

            if (w_valid_i && load_i && imem_write_range_w && !imem_is_high_w) begin
                imem_low_data_r  <= w_data_i;
                imem_low_word_r  <= imem_word_w;
                imem_low_valid_r <= 1'b1;
            end
            if (imem_write_enable_o)
                imem_low_valid_r <= 1'b0;

            if (read_pending_r) begin
                r_data_valid_o <= 1'b1;
                if (read_is_pe_w) begin
                    r_data_o <= select_mem_data(ext_mem_read_data_i, read_pe_id_q);
                end else begin
                    case (read_addr_r)
                        STATUS_ADDR: r_data_o <= {27'b0, 1'b0, read_i, exec_i, load_i, idle_i};
                        COUNT_ADDR:  r_data_o <= {21'b0, program_word_count_r};
                        PC_ADDR:     r_data_o <= {22'b0, current_pc_i};
                        default:     r_data_o <= 32'b0;
                    endcase
                end
            end

            read_pending_r <= r_valid_i;
            if (r_valid_i) begin
                read_addr_r  <= r_addr_i;
                read_pe_id_q <= (r_addr_i - PE_MEM_BASE) >> 12;
            end
        end
    end
endmodule
