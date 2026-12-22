`timescale 1ns/1ps

module TB_CGLA_Row_Connection;
    parameter CLK_PERIOD=10;
    reg CLK,RST,execute_i;
    reg [63:0] instruction_i;
    reg [255:0] source_bus_i;
    wire [255:0] destination_bus_o;
    integer pass_count,fail_count;

    CGLA_Row_Connection dut(.CLK(CLK),.RST(RST),.execute_i(execute_i),
        .instruction_i(instruction_i),.source_bus_i(source_bus_i),.destination_bus_o(destination_bus_o));
    initial begin CLK=0; forever #(CLK_PERIOD/2) CLK=~CLK; end

    initial begin
        RST=0;execute_i=0;instruction_i=0;pass_count=0;fail_count=0;
        source_bus_i={32'h11,32'h12,32'h21,32'h22,32'h31,32'h32,32'h41,32'h42};
        repeat(2) @(posedge CLK); @(negedge CLK);RST=1;
        // Select 0,1,2,3,4,5,6,7
        instruction_i={40'b0,3'd0,3'd1,3'd2,3'd3,3'd4,3'd5,3'd6,3'd7};execute_i=1;
        @(negedge CLK);execute_i=0;
        if(destination_bus_o===source_bus_i) begin pass_count=pass_count+1;$display("[PASS] all eight select values");end
        else begin fail_count=fail_count+1;$display("[FAIL] select map");end
        // Fanout S11 to all outputs.
        @(negedge CLK);instruction_i=64'b0;execute_i=1;
        @(negedge CLK);execute_i=0;
        if(destination_bus_o==={8{32'h11}}) begin pass_count=pass_count+1;$display("[PASS] fanout");end
        else begin fail_count=fail_count+1;$display("[FAIL] fanout");end
        $display("TOTAL=%0d PASS=%0d FAIL=%0d",pass_count+fail_count,pass_count,fail_count);
        #20 $finish;
    end
endmodule
