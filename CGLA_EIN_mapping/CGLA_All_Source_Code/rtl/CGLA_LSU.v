`timescale 1ns/1ps

module CGLA_LSU (
    input  wire        execute_i,
    input  wire        mux_select_i,
    input  wire        lsu_op_i,
    input  wire [9:0]  addr_i,
    input  wire [31:0] store_data_i,

    output wire        mem_read_enable_o,
    output wire        mem_write_enable_o,
    output wire [9:0]  mem_addr_o,
    output wire [31:0] mem_write_data_o
);
    assign mem_read_enable_o  = execute_i && (!lsu_op_i) && mux_select_i;
    assign mem_write_enable_o = execute_i && lsu_op_i;
    assign mem_addr_o         = addr_i;
    assign mem_write_data_o   = store_data_i;
endmodule
