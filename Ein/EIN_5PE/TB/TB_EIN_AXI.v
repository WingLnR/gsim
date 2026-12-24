`timescale 1ns/1ps

module tb_EIN_AXI;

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
    // DUT: AXI4-Lite IP
    // ================================================================
    reg         CLK;
    reg         RST;
    reg  [13:0] awaddr;
    reg         awvalid;
    wire        awready;
    reg  [31:0] wdata;
    reg  [3:0]  wstrb;
    reg         wvalid;
    wire        wready;
    wire [1:0]  bresp;
    wire        bvalid;
    reg         bready;
    reg  [13:0] araddr;
    reg         arvalid;
    wire        arready;
    wire [31:0] rdata;
    wire [1:0]  rresp;
    wire        rvalid;
    reg         rready;

    EIN_Acceleration_IP_v1_0 #(
        .DATA_W(DATA_W),
        .FRAC_W(FRAC_W)
    ) dut (
        .s00_axi_aclk    (CLK),
        .s00_axi_aresetn (RST),
        .s00_axi_awaddr  (awaddr),
        .s00_axi_awprot  (3'b000),
        .s00_axi_awvalid (awvalid),
        .s00_axi_awready (awready),
        .s00_axi_wdata   (wdata),
        .s00_axi_wstrb   (wstrb),
        .s00_axi_wvalid  (wvalid),
        .s00_axi_wready  (wready),
        .s00_axi_bresp   (bresp),
        .s00_axi_bvalid  (bvalid),
        .s00_axi_bready  (bready),
        .s00_axi_araddr  (araddr),
        .s00_axi_arprot  (3'b000),
        .s00_axi_arvalid (arvalid),
        .s00_axi_arready (arready),
        .s00_axi_rdata   (rdata),
        .s00_axi_rresp   (rresp),
        .s00_axi_rvalid  (rvalid),
        .s00_axi_rready  (rready)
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
    integer delay;
    integer seed;
    integer axi_error;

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
        if (dut.EIN_Acceleration_IP_v1_0_S00_AXI_inst.u_EIN_Core.datapath_start_w)
            exec_cycles <= 1;
        else if (!dut.EIN_Acceleration_IP_v1_0_S00_AXI_inst.u_EIN_Core.READ_ready_w)
            exec_cycles <= exec_cycles + 1;
    end

    // ================================================================
    // AXI4-Lite master. Signals change on the falling edge, handshakes
    // are sampled on the rising edge. BREADY / RREADY are raised before
    // VALID or up to 3 cycles after it, chosen at random.
    // ================================================================
    task axi_write;
        input [13:0] addr;
        input [31:0] data;
        input [3:0]  strb;
        input [1:0]  expect_resp;
        reg          done;
        begin
            delay = $random(seed) & 3;
            @(negedge CLK);
            awaddr  = addr;
            wdata   = data;
            wstrb   = strb;
            awvalid = 1'b1;
            wvalid  = 1'b1;
            bready  = (delay == 0);

            done = 1'b0;
            while (!done) begin
                @(posedge CLK);
                done = awready && wready;
            end
            @(negedge CLK);
            awvalid = 1'b0;
            wvalid  = 1'b0;

            while (!bvalid) @(negedge CLK);
            repeat (delay) begin
                @(negedge CLK);
                if (!bvalid) axi_error = axi_error + 1;
            end
            if (bresp !== expect_resp) axi_error = axi_error + 1;
            bready = 1'b1;
            @(negedge CLK);
            bready = 1'b0;
        end
    endtask

    task axi_read;
        input  [13:0] addr;
        output [31:0] data;
        reg           done;
        begin
            delay = $random(seed) & 3;
            @(negedge CLK);
            araddr  = addr;
            arvalid = 1'b1;
            rready  = (delay == 0);

            done = 1'b0;
            while (!done) begin
                @(posedge CLK);
                done = arready;
            end
            @(negedge CLK);
            arvalid = 1'b0;

            while (!rvalid) @(negedge CLK);
            data = rdata;
            repeat (delay) begin
                @(negedge CLK);
                // RVALID and RDATA must stay stable until RREADY
                if (!rvalid || (rdata !== data)) axi_error = axi_error + 1;
            end
            if (rresp !== 2'b00) axi_error = axi_error + 1;
            rready = 1'b1;
            @(negedge CLK);
            rready = 1'b0;
        end
    endtask

    // Core word address -> AXI byte address
    task write_reg;
        input [W_ADDR_BITS-1:0] addr;
        input [31:0]            data;
        begin
            axi_write({3'b000, addr, 2'b00}, data, 4'hF, 2'b00);
        end
    endtask

    task read_reg;
        input  [R_ADDR_BITS-1:0] addr;
        output [31:0]            data;
        begin
            axi_read({addr, 2'b00}, data);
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
            awaddr  = 14'b0;
            awvalid = 1'b0;
            wdata   = 32'b0;
            wstrb   = 4'b0;
            wvalid  = 1'b0;
            bready  = 1'b0;
            araddr  = 14'b0;
            arvalid = 1'b0;
            rready  = 1'b0;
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
        seed           = 1;
        axi_error      = 0;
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
            $display("          EIN AXI-LITE IP VERIFICATION");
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
                        if (dut.EIN_Acceleration_IP_v1_0_S00_AXI_inst.u_EIN_Core.LOAD_ready_w !== 1'b1) begin
                            mismatch_count = mismatch_count + 1;
                            $display("       START accepted with missing input");
                        end
                    end
                    write_reg(T_BASE_ADDR + q*8 + 4, ps_data);
                end

                // Must not change anything: partial word, and an address
                // outside the write map that would alias to table 0
                axi_write(14'h0010, 32'h0BAD_0BAD, 4'b0011, 2'b10);
                axi_write(14'h0810, 32'h0BAD_0BAD, 4'b1111, 2'b00);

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
            $display("AXI ERRORS      : %0d", axi_error);
            if (file_error != 0)
                $display("[ERROR] Vector file is truncated or malformed");
            if ((fail_count == 0) && (testcase_count > 0) && (file_error == 0) &&
                (axi_error == 0))
                $display("RESULT          : ALL TESTS PASSED");
            else
                $display("RESULT          : TEST FAILED");
            $display("====================================================");

            #100;
            $finish;
        end
    end

endmodule
