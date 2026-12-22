`timescale 1ns/1ps
// Testbench EIN trên CGLA_Core (RTL template không sửa).
// Phát lại đúng các file VIVADOSIL sinh ra, từng tile: nạp data -> nạp lệnh -> START -> đọc -> so golden.
//   vvp tb_ein +DIR=Embedded_Software/EIN +TILES=2
module TB_CGLA_EIN_Core;
    localparam [31:0] CONTROL_ADDR = 32'h0, STATUS_ADDR = 32'h4, COUNT_ADDR = 32'h8;

    reg         CLK, RST;
    reg         w_valid_i, r_valid_i;
    reg  [31:0] w_addr_i, w_data_i, r_addr_i;
    wire [31:0] r_data_o;
    wire        w_ready_o, r_data_valid_o, r_ready_o;

    reg [8*200-1:0] dir;
    reg [8*260-1:0] name;
    integer tiles, t, f, c, words, guard, checked, failed, exec_cycles, tile_cycles;
    reg [31:0] addr, value, got;
    reg [63:0] inst;
    // %h của $fscanf đọc luôn dấu "_", nên mỗi dòng AAAAAAAA_DDDD... là một số ghép.
    reg [63:0] rec64;
    reg [95:0] rec96;

    CGLA_Core dut (
        .CLK(CLK), .RST(RST),
        .w_valid_i(w_valid_i), .w_addr_i(w_addr_i), .w_data_i(w_data_i), .w_ready_o(w_ready_o),
        .r_valid_i(r_valid_i), .r_addr_i(r_addr_i), .r_data_o(r_data_o),
        .r_data_valid_o(r_data_valid_o), .r_ready_o(r_ready_o)
    );

    initial begin CLK = 1'b0; forever #5 CLK = ~CLK; end
    always @(posedge CLK) if (dut.exec_w) tile_cycles = tile_cycles + 1;

    task bus_write;
        input [31:0] a, d;
        begin
            @(negedge CLK); w_valid_i = 1'b1; w_addr_i = a; w_data_i = d;
            @(negedge CLK); w_valid_i = 1'b0;
        end
    endtask

    task bus_read;
        input  [31:0] a;
        output [31:0] d;
        integer n;
        begin
            @(negedge CLK); r_valid_i = 1'b1; r_addr_i = a;
            @(negedge CLK); r_valid_i = 1'b0;
            n = 0;
            while (r_data_valid_o !== 1'b1 && n < 20) begin @(negedge CLK); n = n + 1; end
            d = (r_data_valid_o === 1'b1) ? r_data_o : 32'hXXXX_XXXX;
        end
    endtask

    task open_file;
        input [8*24-1:0] file;
        begin
            $sformat(name, "%0s/tile%0d/%0s", dir, t, file);
            f = $fopen(name, "r");
            if (f == 0) begin $display("[FAIL] khong mo duoc %0s", name); $finish; end
        end
    endtask

    initial begin
        if (!$value$plusargs("DIR=%s", dir)) dir = "Embedded_Software/EIN";
        if (!$value$plusargs("TILES=%d", tiles)) tiles = 1;
        RST = 0; w_valid_i = 0; r_valid_i = 0; w_addr_i = 0; w_data_i = 0; r_addr_i = 0;
        checked = 0; failed = 0; exec_cycles = 0; tile_cycles = 0;
        repeat (5) @(posedge CLK);
        @(negedge CLK) RST = 1;

        for (t = 0; t < tiles; t = t + 1) begin
            bus_write(CONTROL_ADDR, 32'd1);                     // IDLE -> LOAD
            open_file("Data_File.hex");
            c = $fscanf(f, "%h", rec64);
            while (c == 1) begin
                {addr, value} = rec64;
                bus_write(addr, value);
                c = $fscanf(f, "%h", rec64);
            end
            $fclose(f);

            words = 0;
            open_file("Instruction_File.hex");
            c = $fscanf(f, "%h", rec96);
            while (c == 1) begin
                {addr, inst} = rec96;
                bus_write(addr, inst[31:0]);
                bus_write(addr + 32'd4, inst[63:32]);
                words = words + 1;
                c = $fscanf(f, "%h", rec96);
            end
            $fclose(f);
            bus_write(COUNT_ADDR, words);

            tile_cycles = 0;
            bus_write(CONTROL_ADDR, 32'd2);                     // START
            got = 0; guard = 0;
            while (got[3] !== 1'b1 && guard < 2000) begin
                bus_read(STATUS_ADDR, got);
                guard = guard + 1;
            end
            if (got[3] !== 1'b1) begin $display("[FAIL] timeout tile %0d", t); $finish; end
            exec_cycles = exec_cycles + tile_cycles;

            open_file("Golden_File.hex");
            c = $fscanf(f, "%h", rec64);
            while (c == 1) begin
                {addr, value} = rec64;
                bus_read(addr, got);
                checked = checked + 1;
                if (got !== value) begin
                    failed = failed + 1;
                    if (failed <= 10)
                        $display("[FAIL] tile %0d addr %h: %h, golden %h", t, addr, got, value);
                end
                c = $fscanf(f, "%h", rec64);
            end
            $fclose(f);
            bus_write(CONTROL_ADDR, 32'd4);                     // STOP
        end
        $display("[RTL] %0d tile, %0d phan tu, sai %0d, EXEC %0d chu ky -> %0s",
                 tiles, checked, failed, exec_cycles,
                 (failed == 0 && checked > 0) ? "PASS" : "FAIL");
        $finish;
    end
endmodule
