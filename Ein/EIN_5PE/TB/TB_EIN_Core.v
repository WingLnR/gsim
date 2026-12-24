`timescale 1ns/1ps

module tb_EIN_Core;

    // ================================================================
    // Parameters -- change the two paths to your absolute paths
    // ================================================================
    parameter DATA_W      = 32;
    parameter FRAC_W      = 30;
    parameter W_ADDR_BITS = 9;
    parameter R_ADDR_BITS = 12;
    parameter CLK_PERIOD  = 10;

    parameter INPUT_VECTOR_FILE  = "D:/Ein/EIN_5PE/C_Modeling/input_vectors.txt";
    parameter GOLDEN_OUTPUT_FILE = "D:/Ein/EIN_5PE/C_Modeling/golden_output.txt";

    localparam [W_ADDR_BITS-1:0] T_BASE_ADDR          = 9'h000;
    localparam [W_ADDR_BITS-1:0] N_BASE_ADDR          = 9'h100;
    localparam [W_ADDR_BITS-1:0] LOAD_BASE_ADDR       = 9'h101;
    localparam [W_ADDR_BITS-1:0] START_BASE_ADDR      = 9'h102;
    localparam [W_ADDR_BITS-1:0] STOP_BASE_ADDR       = 9'h103;
    localparam [R_ADDR_BITS-1:0] READ_READY_BASE_ADDR = 12'hC00;

    // ================================================================
    // DUT
    // ================================================================
    reg                    CLK;
    reg                    RST;
    reg                    w_addr_valid_i;
    reg  [31:0]            w_data_i;
    reg  [W_ADDR_BITS-1:0] w_addr_i;
    reg                    r_addr_valid_i;
    reg  [R_ADDR_BITS-1:0] r_addr_i;
    wire [31:0]            r_data_o;

    EIN_Core #(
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

    reg [31:0] n_data;
    reg [31:0] ext_data;
    reg [31:0] bank_data;
    reg [31:0] ox_data;
    reg [31:0] oy_data;
    reg [31:0] cx_data;
    reg [31:0] cy_data;
    reg [31:0] ps_data;
    reg [31:0] m_data;
    reg [31:0] cycle_data;
    reg [31:0] golden_addr;
    reg [31:0] golden_e;
    reg [31:0] actual_e;
    reg [31:0] read_ready_data;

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

    task wait_read_ready;
        begin
            read_ready_data = 32'b0;
            timeout_count   = 0;
            while ((read_ready_data[0] !== 1'b1) && (timeout_count < 100)) begin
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
    // input_vectors.txt, per testcase:
    //   N EXT BANK
    //   N lines: open_x open_y close_x close_y pass
    // golden_output.txt, per testcase:
    //   M CYCLES
    //   M lines: read_address value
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
            $display("          EIN_CORE 5 PE VERIFICATION");
            $display("====================================================");

            reset_dut;

            scan_status = $fscanf(input_fd, "%h %h %h\n", n_data, ext_data, bank_data);

            while ((scan_status == 3) && (file_error == 0)) begin
                testcase_count = testcase_count + 1;
                mismatch_count = 0;

                // IDLE -> LOAD
                write_reg(LOAD_BASE_ADDR, 32'h0000_0001);
                write_reg(N_BASE_ADDR, n_data);

                for (q = 0; q < n_data; q = q + 1) begin
                    scan_status = $fscanf(input_fd, "%h %h %h %h %h\n",
                                          ox_data, oy_data, cx_data, cy_data, ps_data);
                    if (scan_status != 5) file_error = 1;

                    if ((ox_data == cx_data) && (oy_data == cy_data)) begin
                        write_reg(T_BASE_ADDR + q*8 + 5, ox_data);
                        write_reg(T_BASE_ADDR + q*8 + 6, oy_data);
                    end
                    else begin
                        write_reg(T_BASE_ADDR + q*8 + 0, ox_data);
                        write_reg(T_BASE_ADDR + q*8 + 1, oy_data);
                        write_reg(T_BASE_ADDR + q*8 + 2, cx_data);
                        write_reg(T_BASE_ADDR + q*8 + 3, cy_data);
                    end

                    // START must be ignored while one table is missing
                    if (q == n_data - 1) begin
                        write_reg(START_BASE_ADDR, 32'h0000_0001);
                        if (dut.LOAD_ready_w !== 1'b1) begin
                            mismatch_count = mismatch_count + 1;
                            $display("       START accepted with missing input");
                        end
                    end
                    write_reg(T_BASE_ADDR + q*8 + 4, ps_data);
                end

                // LOAD -> EXEC
                write_reg(START_BASE_ADDR,
                          {29'b0, bank_data[0], ext_data[0], 1'b1});

                // Writes outside LOAD state must be ignored. The table and
                // N are read back / used later, so a wrong write is caught.
                write_reg(T_BASE_ADDR + 4, 32'h1234_5678);
                write_reg(N_BASE_ADDR, 32'd3);

                wait_read_ready;

                if (read_ready_data[0] !== 1'b1) begin
                    $display("[FAIL] TC=%0d : TIMEOUT", testcase_count);
                    mismatch_count = mismatch_count + 1;
                end

                scan_status = $fscanf(golden_fd, "%h %h\n", m_data, cycle_data);
                if (scan_status != 2) file_error = 1;

                if (exec_cycles != cycle_data) begin
                    mismatch_count = mismatch_count + 1;
                    $display("       CYCLES DUT=%0d MODEL=%0d", exec_cycles, cycle_data);
                end

                for (j = 0; (j < m_data) && (file_error == 0); j = j + 1) begin
                    scan_status = $fscanf(golden_fd, "%h %h\n", golden_addr, golden_e);
                    if (scan_status != 2) file_error = 1;
                    read_reg(golden_addr[R_ADDR_BITS-1:0], actual_e);
                    if (actual_e !== golden_e) begin
                        mismatch_count = mismatch_count + 1;
                        if (mismatch_count <= 5)
                            $display("       ADDR=%03h DUT=%08h GOLDEN=%08h",
                                     golden_addr[11:0], actual_e, golden_e);
                    end
                end

                if (mismatch_count == 0) begin
                    pass_count = pass_count + 1;
                    $display("[PASS] TC=%0d N=%0d EXT=%0d BANK=%0d READS=%0d EXEC=%0d cycles",
                             testcase_count, n_data, ext_data, bank_data, m_data, exec_cycles);
                end
                else begin
                    fail_count = fail_count + 1;
                    $display("[FAIL] TC=%0d N=%0d EXT=%0d BANK=%0d MISMATCH=%0d",
                             testcase_count, n_data, ext_data, bank_data, mismatch_count);
                end

                // READ -> IDLE
                write_reg(STOP_BASE_ADDR, 32'h0000_0001);
                repeat (2) @(posedge CLK);

                scan_status = $fscanf(input_fd, "%h %h %h\n", n_data, ext_data, bank_data);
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
