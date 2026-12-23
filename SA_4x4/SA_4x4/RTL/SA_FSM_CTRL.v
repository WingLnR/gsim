`timescale 1ns/1ps

module SA_FSM_CTRL (
    input  wire CLK,
    input  wire RST,

    // Command signals from SA_Arbiter
    input  wire arbiter_load_i,
    input  wire arbiter_start_i,
    input  wire arbiter_stop_i,

    // Status from Input Memory / Datapath
    input  wire all_inputs_valid_i,
    input  wire datapath_done_i,

    // Toward Datapath / memories
    output wire datapath_start_o,
    output wire clear_input_valid_o,

    // High only in LOAD state: input memory may be written
    output wire LOAD_ready_o,

    // High only in READ state: results may be read
    output wire READ_ready_o
);

    localparam [1:0] IDLE = 2'd0;
    localparam [1:0] LOAD = 2'd1;
    localparam [1:0] EXEC = 2'd2;
    localparam [1:0] READ = 2'd3;

    reg [1:0] state_r;
    reg [1:0] next_state_r;

    reg datapath_start_r;

    always @(posedge CLK or negedge RST) begin
        if (!RST)
            state_r <= IDLE;
        else
            state_r <= next_state_r;
    end

    always @(*) begin
        next_state_r     = state_r;
        datapath_start_r = 1'b0;

        case (state_r)
            IDLE: begin
                if (arbiter_load_i)
                    next_state_r = LOAD;
            end

            LOAD: begin
                if (arbiter_start_i && all_inputs_valid_i) begin
                    datapath_start_r = 1'b1;
                    next_state_r     = EXEC;
                end
            end

            EXEC: begin
                if (datapath_done_i)
                    next_state_r = READ;
            end

            READ: begin
                if (arbiter_stop_i)
                    next_state_r = IDLE;
            end

            default: begin
                next_state_r = IDLE;
            end
        endcase
    end

    assign datapath_start_o    = datapath_start_r;
    assign clear_input_valid_o = datapath_start_r;
    assign LOAD_ready_o        = (state_r == LOAD);
    assign READ_ready_o        = (state_r == READ);

endmodule
