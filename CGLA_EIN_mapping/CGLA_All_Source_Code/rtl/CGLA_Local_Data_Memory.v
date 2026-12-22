`timescale 1ns/1ps

module CGLA_Local_Data_Memory #(
    parameter ADDR_BITS = 10,
    parameter DATA_BITS = 32
)(
    input  wire                  CLK,

    // Port A: dedicated PE/LSU port
    input  wire                  pe_write_enable_i,
    input  wire                  pe_read_enable_i,
    input  wire [ADDR_BITS-1:0]  pe_addr_i,
    input  wire [DATA_BITS-1:0]  pe_write_data_i,
    output wire [DATA_BITS-1:0]  pe_read_data_o,

    // Port B: dedicated external Arbiter port
    input  wire                  ext_write_enable_i,
    input  wire                  ext_read_enable_i,
    input  wire [ADDR_BITS-1:0]  ext_addr_i,
    input  wire [DATA_BITS-1:0]  ext_write_data_i,
    output wire [DATA_BITS-1:0]  ext_read_data_o
);
    localparam DEPTH = (1 << ADDR_BITS);

    // Keep the array free of reset logic. This follows the reference
    // Median_Filter_BRAM_Bank style and allows Vivado to infer block RAM.
    (* ram_style = "block" *) reg [DATA_BITS-1:0] mem [0:DEPTH-1];

    reg [DATA_BITS-1:0] pe_read_data_r;
    reg [DATA_BITS-1:0] ext_read_data_r;

    // Port A - synchronous read/write.
    always @(posedge CLK) begin
        if (pe_write_enable_i)
            mem[pe_addr_i] <= pe_write_data_i;
        if (pe_read_enable_i)
            pe_read_data_r <= mem[pe_addr_i];
    end

    // Port B - synchronous read/write.
    // System control prevents simultaneous same-address writes from A and B.
    always @(posedge CLK) begin
        if (ext_write_enable_i)
            mem[ext_addr_i] <= ext_write_data_i;
        if (ext_read_enable_i)
            ext_read_data_r <= mem[ext_addr_i];
    end

    assign pe_read_data_o  = pe_read_data_r;
    assign ext_read_data_o = ext_read_data_r;
endmodule
