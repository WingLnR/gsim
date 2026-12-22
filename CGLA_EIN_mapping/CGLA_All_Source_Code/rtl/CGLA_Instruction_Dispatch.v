`timescale 1ns/1ps

module CGLA_Instruction_Dispatch (
    input  wire        CLK,
    input  wire        RST,
    input  wire        start_i,
    input  wire        exec_enable_i,
    input  wire [10:0] program_word_count_i,

    output wire        imem_read_enable_o,
    output wire [9:0]  imem_read_addr_o,
    input  wire [63:0] imem_read_data_i,

    output reg         issue_valid_o,
    output reg  [2:0]  issue_phase_o,
    output reg  [63:0] issue_instruction_o,
    output wire [9:0]  current_pc_o,
    output reg         done_o
);
    reg [10:0] fetch_count_r;
    reg [2:0]  fetch_phase_r;
    reg [2:0]  returned_phase_r;
    reg        fetch_pending_r;
    reg        running_r;

    assign imem_read_enable_o = running_r && exec_enable_i &&
                                (fetch_count_r < program_word_count_i);
    assign imem_read_addr_o   = fetch_count_r[9:0];
    assign current_pc_o       = fetch_count_r[9:0];

    always @(posedge CLK or negedge RST) begin
        if (!RST) begin
            fetch_count_r       <= 11'd0;
            fetch_phase_r       <= 3'd0;
            returned_phase_r    <= 3'd0;
            fetch_pending_r     <= 1'b0;
            running_r           <= 1'b0;
            issue_valid_o       <= 1'b0;
            issue_phase_o       <= 3'd0;
            issue_instruction_o <= 64'b0;
            done_o              <= 1'b0;
        end else begin
            issue_valid_o <= 1'b0;
            done_o        <= 1'b0;

            if (start_i) begin
                fetch_count_r    <= 11'd0;
                fetch_phase_r    <= 3'd0;
                fetch_pending_r  <= 1'b0;
                running_r        <= 1'b1;
            end else if (running_r && exec_enable_i) begin
                // Consume data returned by the previous synchronous BRAM read.
                if (fetch_pending_r) begin
                    issue_valid_o       <= 1'b1;
                    issue_phase_o       <= returned_phase_r;
                    issue_instruction_o <= imem_read_data_i;
                end

                // Launch next BRAM read.
                if (fetch_count_r < program_word_count_i) begin
                    returned_phase_r <= fetch_phase_r;
                    fetch_pending_r  <= 1'b1;
                    fetch_count_r    <= fetch_count_r + 11'd1;
                    fetch_phase_r    <= fetch_phase_r + 3'd1;
                end else begin
                    fetch_pending_r <= 1'b0;
                    if (fetch_pending_r) begin
                        // Last returned instruction is placed in issue registers now.
                        // Keep EXEC alive one more edge; done is seen after it executes.
                        running_r <= 1'b0;
                        done_o    <= 1'b1;
                    end else begin
                        running_r <= 1'b0;
                        done_o    <= 1'b1;
                    end
                end
            end
        end
    end
endmodule
