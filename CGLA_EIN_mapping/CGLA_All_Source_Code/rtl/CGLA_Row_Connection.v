`timescale 1ns/1ps

module CGLA_Row_Connection (
    input  wire         CLK,
    input  wire         RST,
    input  wire         execute_i,
    input  wire [63:0]  instruction_i,
    input  wire [255:0] source_bus_i,
    output wire [255:0] destination_bus_o
);
    reg [31:0] d_r [0:7];
    integer i;
    reg [2:0] sel_r;
    reg [31:0] selected_r;

    function [31:0] select_source;
        input [255:0] bus;
        input [2:0] sel;
        begin
            case (sel)
                3'd0: select_source = bus[255:224];
                3'd1: select_source = bus[223:192];
                3'd2: select_source = bus[191:160];
                3'd3: select_source = bus[159:128];
                3'd4: select_source = bus[127:96];
                3'd5: select_source = bus[95:64];
                3'd6: select_source = bus[63:32];
                3'd7: select_source = bus[31:0];
                default: select_source = 32'b0;
            endcase
        end
    endfunction

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            for (i = 0; i < 8; i = i + 1)
                d_r[i] <= 32'b0;
        end else if (execute_i) begin
            d_r[0] <= select_source(source_bus_i, instruction_i[23:21]);
            d_r[1] <= select_source(source_bus_i, instruction_i[20:18]);
            d_r[2] <= select_source(source_bus_i, instruction_i[17:15]);
            d_r[3] <= select_source(source_bus_i, instruction_i[14:12]);
            d_r[4] <= select_source(source_bus_i, instruction_i[11:9]);
            d_r[5] <= select_source(source_bus_i, instruction_i[8:6]);
            d_r[6] <= select_source(source_bus_i, instruction_i[5:3]);
            d_r[7] <= select_source(source_bus_i, instruction_i[2:0]);
        end
    end

    assign destination_bus_o = {d_r[0], d_r[1], d_r[2], d_r[3],
                                d_r[4], d_r[5], d_r[6], d_r[7]};
endmodule
