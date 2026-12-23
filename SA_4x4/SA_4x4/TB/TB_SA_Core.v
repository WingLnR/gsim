`timescale 1ns/1ps

module tb_SA_Core;

    // ================================================================
    // Parameters -- change the two paths to your absolute paths
    // ================================================================
    parameter DATA_W      = 16;
    parameter FRAC_W      = 14;
    parameter W_ADDR_BITS = 9;
    parameter R_ADDR_BITS = 9;
    parameter CLK_PERIOD  = 10;

    parameter INPUT_VECTOR_FILE  = "../C_Modeling/input_vectors.txt";
    parameter GOLDEN_OUTPUT_FILE = "../C_Modeling/golden_output.txt";

    // ================================================================
    // Address map
    // ================================================================
    localparam [W_ADDR_BITS-1:0] WORD_BASE_ADDR       = 9'h000;
    localparam [W_ADDR_BITS-1:0] T_BASE_ADDR          = 9'h100;
    localparam [W_ADDR_BITS-1:0] K_BASE_ADDR          = 9'h110;
    localparam [W_ADDR_BITS-1:0] LOAD_BASE_ADDR       = 9'h111;
    localparam [W_ADDR_BITS-1:0] START_BASE_ADDR      = 9'h112;
    localparam [W_ADDR_BITS-1:0] STOP_BASE_ADDR       = 9'h113;

    localparam [R_ADDR_BITS-1:0] E_BASE_ADDR          = 9'h000;
    localparam [R_ADDR_BITS-1:0] READ_READY_BASE_ADDR = 9'h100;

    // ================================================================
    // DUT signals
    // ================================================================
    reg                    CLK;
    reg                    RST;
    reg                    w_addr_valid_i;
    reg  [31:0]            w_data_i;
    reg  [W_ADDR_BITS-1:0] w_addr_i;
    reg                    r_addr_valid_i;
    reg  [R_ADDR_BITS-1:0] r_addr_i;
    wire [31:0]            r_data_o;

    // ================================================================
    // Test variables
    // ================================================================
    integer input_fd;
    integer golden_fd;
    integer scan_status;
    integer file_error;

    integer testcase_count;
    integer pass_count;
    integer fail_count;
    integer mismatch_count;
    integer timeout_count;
    integer exec_cycles;
    integer q, j;

    reg [31:0] accum_data;
    reg [31:0] k_data;
    reg [31:0] z_data;
    reg [31:0] x_data;
    reg [31:0] y_data;
    reg [31:0] golden_e;
    reg [31:0] actual_e;
    reg [31:0] read_ready_data;

    SA_Core #(
        .DATA_W     (DATA_W),
        .FRAC_W     (FRAC_W),
        .W_ADDR_BITS(W_ADDR_BITS),
        .R_ADDR_BITS(R_ADDR_BITS)
    ) dut (
        .CLK            (CLK),
        .RST            (RST),
        .w_addr_valid_i (w_addr_valid_i),
        .w_data_i       (w_data_i),
        .w_addr_i       (w_addr_i),
        .r_addr_valid_i (r_addr_valid_i),
        .r_addr_i       (r_addr_i),
        .r_data_o       (r_data_o)
    );

    // ================================================================
    // Clock generation
    // ================================================================
    initial begin
        CLK = 1'b0;
        forever begin
            #(CLK_PERIOD/2);
            CLK = ~CLK;
        end
    end

    // Cycles from START accepted to READ state
    always @(posedge CLK) begin
        if (dut.datapath_start_w)
            exec_cycles <= 1;
        else if (!dut.READ_ready_w)
            exec_cycles <= exec_cycles + 1;
    end

    // ================================================================
    // Write task
    // ================================================================
    task write_reg;
        input [W_ADDR_BITS-1:0] addr;
        input [31:0]            data;
        begin
            @(negedge CLK);
            w_addr_valid_i = 1'b1;
            w_addr_i       = addr;
            w_data_i       = data;
            @(negedge CLK);
            w_addr_valid_i = 1'b0;
            w_addr_i       = {W_ADDR_BITS{1'b0}};
            w_data_i       = 32'b0;
        end
    endtask

    // ================================================================
    // Read task
    // ================================================================
    task read_reg;
        input  [R_ADDR_BITS-1:0] addr;
        output [31:0]            data;
        begin
            @(negedge CLK);
            r_addr_valid_i = 1'b1;
            r_addr_i       = addr;
            @(negedge CLK);
            r_addr_valid_i = 1'b0;
            r_addr_i       = {R_ADDR_BITS{1'b0}};
            @(negedge CLK);
            data = r_data_o;
        end
    endtask

    // ================================================================
    // Wait until READ_READY = 1
    // ================================================================
    task wait_read_ready;
        begin
            read_ready_data = 32'b0;
            timeout_count   = 0;
            while ((read_ready_data[0] !== 1'b1) && (timeout_count < 200)) begin
                read_reg(READ_READY_BASE_ADDR, read_ready_data);
                timeout_count = timeout_count + 1;
            end
        end
    endtask

    task reset_dut;
        begin
            RST            = 1'b0;
            w_addr_valid_i = 1'b0;
            w_data_i       = 32'b0;
            w_addr_i       = {W_ADDR_BITS{1'b0}};
            r_addr_valid_i = 1'b0;
            r_addr_i       = {R_ADDR_BITS{1'b0}};
            repeat (5) @(posedge CLK);
            @(negedge CLK);
            RST = 1'b1;
            repeat (2) @(posedge CLK);
        end
    endtask

    // ================================================================
    // Main test
    //
    // input_vectors.txt, per testcase:   golden_output.txt:
    //   ACCUM K                            K lines, e_in[j]
    //   4 lines: z x y  (qubit 0 first)
    //   K lines: x z    (4 bits each)
    // ================================================================
    initial begin
        RST            = 1'b1;
        w_addr_valid_i = 1'b0;
        w_data_i       = 32'b0;
        w_addr_i       = {W_ADDR_BITS{1'b0}};
        r_addr_valid_i = 1'b0;
        r_addr_i       = {R_ADDR_BITS{1'b0}};
        testcase_count = 0;
        pass_count     = 0;
        fail_count     = 0;
        exec_cycles    = 0;
        file_error     = 0;

        input_fd  = $fopen(INPUT_VECTOR_FILE, "r");
        golden_fd = $fopen(GOLDEN_OUTPUT_FILE, "r");

        if ((input_fd == 0) || (golden_fd == 0)) begin
            $display("[ERROR] Cannot open vector files:");
            $display("        %s", INPUT_VECTOR_FILE);
            $display("        %s", GOLDEN_OUTPUT_FILE);
            $finish;
        end
        else begin
            $display("====================================================");
            $display("          SA_CORE 4x4 VERIFICATION");
            $display("====================================================");

            reset_dut;

            scan_status = $fscanf(input_fd, "%h %h\n", accum_data, k_data);

            while ((scan_status == 2) && (file_error == 0)) begin
                testcase_count = testcase_count + 1;
                mismatch_count = 0;

                // IDLE -> LOAD
                write_reg(LOAD_BASE_ADDR, 32'h0000_0001);

                // Bloch table
                for (q = 0; q < 4; q = q + 1) begin
                    scan_status = $fscanf(input_fd, "%h %h %h\n",
                                          z_data, x_data, y_data);
                    if (scan_status != 3) file_error = 1;
                    write_reg(T_BASE_ADDR + q*4 + 1, z_data);
                    write_reg(T_BASE_ADDR + q*4 + 2, x_data);
                    write_reg(T_BASE_ADDR + q*4 + 3, y_data);
                end

                // Pauli words
                for (j = 0; j < k_data; j = j + 1) begin
                    scan_status = $fscanf(input_fd, "%h %h\n", x_data, z_data);
                    if (scan_status != 2) file_error = 1;
                    write_reg(WORD_BASE_ADDR + j,
                              {12'b0, z_data[3:0], 12'b0, x_data[3:0]});
                end

                write_reg(K_BASE_ADDR, k_data);

                // LOAD -> EXEC
                write_reg(START_BASE_ADDR, {30'b0, accum_data[0], 1'b1});
                wait_read_ready;

                if (read_ready_data[0] !== 1'b1) begin
                    $display("[FAIL] TC=%0d : TIMEOUT", testcase_count);
                    mismatch_count = 1;
                end

                // Compare DUT vs golden
                for (j = 0; j < k_data; j = j + 1) begin
                    scan_status = $fscanf(golden_fd, "%h\n", golden_e);
                    if (scan_status != 1) file_error = 1;
                    read_reg(E_BASE_ADDR + j, actual_e);
                    if (actual_e !== golden_e) begin
                        mismatch_count = mismatch_count + 1;
                        if (mismatch_count <= 5)
                            $display("       j=%0d DUT=%08h GOLDEN=%08h",
                                     j, actual_e, golden_e);
                    end
                end

                if (mismatch_count == 0) begin
                    pass_count = pass_count + 1;
                    $display("[PASS] TC=%0d ACCUM=%0d K=%0d EXEC=%0d cycles",
                             testcase_count, accum_data, k_data, exec_cycles);
                end
                else begin
                    fail_count = fail_count + 1;
                    $display("[FAIL] TC=%0d ACCUM=%0d K=%0d MISMATCH=%0d",
                             testcase_count, accum_data, k_data, mismatch_count);
                end

                // READ -> IDLE
                write_reg(STOP_BASE_ADDR, 32'h0000_0001);
                repeat (2) @(posedge CLK);

                scan_status = $fscanf(input_fd, "%h %h\n", accum_data, k_data);
            end

            $fclose(input_fd);
            $fclose(golden_fd);

            $display("====================================================");
            $display("TOTAL TESTCASES : %0d", testcase_count);
            $display("PASSED          : %0d", pass_count);
            $display("FAILED          : %0d", fail_count);
            if (file_error != 0)
                $display("[ERROR] Vector file is truncated or malformed");
            if ((fail_count == 0) && (testcase_count > 0) && (file_error == 0))
                $display("RESULT          : ALL TESTS PASSED");
            else
                $display("RESULT          : TEST FAILED");
            $display("====================================================");

            #100;
            $finish;
        end
    end

endmodule
