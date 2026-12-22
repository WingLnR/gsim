`timescale 1ns/1ps

module CGLA_PEA (
    input  wire          CLK,
    input  wire          RST,
    input  wire          execute_valid_i,
    input  wire [2:0]    execute_phase_i,
    input  wire [63:0]   instruction_i,

    input  wire [15:0]   ext_mem_write_enable_i,
    input  wire [15:0]   ext_mem_read_enable_i,
    input  wire [159:0]  ext_mem_addr_i,
    input  wire [511:0]  ext_mem_write_data_i,
    output wire [511:0]  ext_mem_read_data_o
);
    wire [255:0] row0_out_w, row1_out_w, row2_out_w, row3_out_w;
    wire [255:0] rc0_out_w, rc1_out_w, rc2_out_w, rc3_out_w;

    wire rc0_en_w = execute_valid_i && (execute_phase_i == 3'd0);
    wire pe0_en_w = execute_valid_i && (execute_phase_i == 3'd1);
    wire rc1_en_w = execute_valid_i && (execute_phase_i == 3'd2);
    wire pe1_en_w = execute_valid_i && (execute_phase_i == 3'd3);
    wire rc2_en_w = execute_valid_i && (execute_phase_i == 3'd4);
    wire pe2_en_w = execute_valid_i && (execute_phase_i == 3'd5);
    wire rc3_en_w = execute_valid_i && (execute_phase_i == 3'd6);
    wire pe3_en_w = execute_valid_i && (execute_phase_i == 3'd7);

    CGLA_Row_Connection u_RC0 (
        .CLK(CLK), .RST(RST), .execute_i(rc0_en_w), .instruction_i(instruction_i),
        .source_bus_i(row3_out_w), .destination_bus_o(rc0_out_w)
    );
    CGLA_PE_Row u_ROW0 (
        .CLK(CLK), .RST(RST), .execute_i(pe0_en_w), .instruction_i(instruction_i),
        .input_bus_i(rc0_out_w), .output_bus_o(row0_out_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[3:0]),
        .ext_mem_read_enable_i(ext_mem_read_enable_i[3:0]),
        .ext_mem_addr_i(ext_mem_addr_i[39:0]),
        .ext_mem_write_data_i(ext_mem_write_data_i[127:0]),
        .ext_mem_read_data_o(ext_mem_read_data_o[127:0])
    );

    CGLA_Row_Connection u_RC1 (
        .CLK(CLK), .RST(RST), .execute_i(rc1_en_w), .instruction_i(instruction_i),
        .source_bus_i(row0_out_w), .destination_bus_o(rc1_out_w)
    );
    CGLA_PE_Row u_ROW1 (
        .CLK(CLK), .RST(RST), .execute_i(pe1_en_w), .instruction_i(instruction_i),
        .input_bus_i(rc1_out_w), .output_bus_o(row1_out_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[7:4]),
        .ext_mem_read_enable_i(ext_mem_read_enable_i[7:4]),
        .ext_mem_addr_i(ext_mem_addr_i[79:40]),
        .ext_mem_write_data_i(ext_mem_write_data_i[255:128]),
        .ext_mem_read_data_o(ext_mem_read_data_o[255:128])
    );

    CGLA_Row_Connection u_RC2 (
        .CLK(CLK), .RST(RST), .execute_i(rc2_en_w), .instruction_i(instruction_i),
        .source_bus_i(row1_out_w), .destination_bus_o(rc2_out_w)
    );
    CGLA_PE_Row u_ROW2 (
        .CLK(CLK), .RST(RST), .execute_i(pe2_en_w), .instruction_i(instruction_i),
        .input_bus_i(rc2_out_w), .output_bus_o(row2_out_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[11:8]),
        .ext_mem_read_enable_i(ext_mem_read_enable_i[11:8]),
        .ext_mem_addr_i(ext_mem_addr_i[119:80]),
        .ext_mem_write_data_i(ext_mem_write_data_i[383:256]),
        .ext_mem_read_data_o(ext_mem_read_data_o[383:256])
    );

    CGLA_Row_Connection u_RC3 (
        .CLK(CLK), .RST(RST), .execute_i(rc3_en_w), .instruction_i(instruction_i),
        .source_bus_i(row2_out_w), .destination_bus_o(rc3_out_w)
    );
    CGLA_PE_Row u_ROW3 (
        .CLK(CLK), .RST(RST), .execute_i(pe3_en_w), .instruction_i(instruction_i),
        .input_bus_i(rc3_out_w), .output_bus_o(row3_out_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[15:12]),
        .ext_mem_read_enable_i(ext_mem_read_enable_i[15:12]),
        .ext_mem_addr_i(ext_mem_addr_i[159:120]),
        .ext_mem_write_data_i(ext_mem_write_data_i[511:384]),
        .ext_mem_read_data_o(ext_mem_read_data_o[511:384])
    );
endmodule
