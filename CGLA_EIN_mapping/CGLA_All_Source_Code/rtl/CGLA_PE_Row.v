`timescale 1ns/1ps

module CGLA_PE_Row (
    input  wire         CLK,
    input  wire         RST,
    input  wire         execute_i,
    input  wire [63:0]  instruction_i,
    input  wire [255:0] input_bus_i,
    output wire [255:0] output_bus_o,

    input  wire [3:0]   ext_mem_write_enable_i,
    input  wire [3:0]   ext_mem_read_enable_i,
    input  wire [39:0]  ext_mem_addr_i,
    input  wire [127:0] ext_mem_write_data_i,
    output wire [127:0] ext_mem_read_data_o
);
    wire [31:0] d1_0_w, d2_0_w, d1_1_w, d2_1_w;
    wire [31:0] d1_2_w, d2_2_w, d1_3_w, d2_3_w;

    CGLA_PE u_PE0 (
        .CLK(CLK), .RST(RST), .execute_i(execute_i), .instruction_i(instruction_i[63:48]),
        .S1_i(input_bus_i[255:224]), .S2_i(input_bus_i[223:192]), .D1_o(d1_0_w), .D2_o(d2_0_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[0]), .ext_mem_read_enable_i(ext_mem_read_enable_i[0]),
        .ext_mem_addr_i(ext_mem_addr_i[9:0]), .ext_mem_write_data_i(ext_mem_write_data_i[31:0]),
        .ext_mem_read_data_o(ext_mem_read_data_o[31:0])
    );
    CGLA_PE u_PE1 (
        .CLK(CLK), .RST(RST), .execute_i(execute_i), .instruction_i(instruction_i[47:32]),
        .S1_i(input_bus_i[191:160]), .S2_i(input_bus_i[159:128]), .D1_o(d1_1_w), .D2_o(d2_1_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[1]), .ext_mem_read_enable_i(ext_mem_read_enable_i[1]),
        .ext_mem_addr_i(ext_mem_addr_i[19:10]), .ext_mem_write_data_i(ext_mem_write_data_i[63:32]),
        .ext_mem_read_data_o(ext_mem_read_data_o[63:32])
    );
    CGLA_PE u_PE2 (
        .CLK(CLK), .RST(RST), .execute_i(execute_i), .instruction_i(instruction_i[31:16]),
        .S1_i(input_bus_i[127:96]), .S2_i(input_bus_i[95:64]), .D1_o(d1_2_w), .D2_o(d2_2_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[2]), .ext_mem_read_enable_i(ext_mem_read_enable_i[2]),
        .ext_mem_addr_i(ext_mem_addr_i[29:20]), .ext_mem_write_data_i(ext_mem_write_data_i[95:64]),
        .ext_mem_read_data_o(ext_mem_read_data_o[95:64])
    );
    CGLA_PE u_PE3 (
        .CLK(CLK), .RST(RST), .execute_i(execute_i), .instruction_i(instruction_i[15:0]),
        .S1_i(input_bus_i[63:32]), .S2_i(input_bus_i[31:0]), .D1_o(d1_3_w), .D2_o(d2_3_w),
        .ext_mem_write_enable_i(ext_mem_write_enable_i[3]), .ext_mem_read_enable_i(ext_mem_read_enable_i[3]),
        .ext_mem_addr_i(ext_mem_addr_i[39:30]), .ext_mem_write_data_i(ext_mem_write_data_i[127:96]),
        .ext_mem_read_data_o(ext_mem_read_data_o[127:96])
    );

    assign output_bus_o = {d1_0_w,d2_0_w,d1_1_w,d2_1_w,d1_2_w,d2_2_w,d1_3_w,d2_3_w};
endmodule
