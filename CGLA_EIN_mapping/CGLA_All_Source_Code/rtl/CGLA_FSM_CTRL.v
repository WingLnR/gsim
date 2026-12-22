`timescale 1ns/1ps

module CGLA_FSM_CTRL (
    input  wire CLK,
    input  wire RST,
    input  wire load_cmd_i,
    input  wire start_cmd_i,
    input  wire stop_cmd_i,
    input  wire dispatch_done_i,
    output wire dispatch_start_o,
    output wire exec_enable_o,
    output wire idle_o,
    output wire load_o,
    output wire exec_o,
    output wire read_o
);
    localparam [1:0] IDLE = 2'd0;
    localparam [1:0] LOAD = 2'd1;
    localparam [1:0] EXEC = 2'd2;
    localparam [1:0] READ = 2'd3;

    reg [1:0] state_r;
    reg [1:0] next_state_r;
    reg dispatch_start_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST)
            state_r <= IDLE;
        else
            state_r <= next_state_r;
    end

    always @(*) begin
        next_state_r = state_r;
        dispatch_start_r = 1'b0;
        case (state_r)
            IDLE: if (load_cmd_i) next_state_r = LOAD;
            LOAD: if (start_cmd_i) begin
                dispatch_start_r = 1'b1;
                next_state_r = EXEC;
            end
            EXEC: if (dispatch_done_i) next_state_r = READ;
            READ: if (stop_cmd_i) next_state_r = IDLE;
            default: next_state_r = IDLE;
        endcase
    end

    assign dispatch_start_o = dispatch_start_r;
    assign exec_enable_o = (state_r == EXEC);
    assign idle_o = (state_r == IDLE);
    assign load_o = (state_r == LOAD);
    assign exec_o = (state_r == EXEC);
    assign read_o = (state_r == READ);
endmodule
