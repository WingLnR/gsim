`timescale 1ns/1ps

module CGLA_Instruction_Memory (
    input  wire        CLK,
    input  wire        write_enable_i,
    input  wire [9:0]  write_addr_i,
    input  wire [63:0] write_data_i,
    input  wire        read_enable_i,
    input  wire [9:0]  read_addr_i,
    output wire [63:0] read_data_o
);
    (* ram_style = "block" *) reg [63:0] mem [0:1023];
    reg [63:0] read_data_r;

    always @(posedge CLK) begin
        if (write_enable_i)
            mem[write_addr_i] <= write_data_i;
        if (read_enable_i)
            read_data_r <= mem[read_addr_i];
    end

    assign read_data_o = read_data_r;
endmodule
