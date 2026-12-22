`timescale 1ns/1ps

// ============================================================================
// AXI4-Lite slave wrapper for CGLA_Core
//
// The CGLA_Core itself uses a small decoded transaction interface. This wrapper
// converts standard 32-bit AXI4-Lite accesses into that internal interface so
// the ARMZYNQ software can access the CGLA IP through Linux UIO/MMIO.
//
// Address convention:
//   S_AXI_AWADDR / S_AXI_ARADDR are byte offsets inside the CGLA IP window.
//   Use C_S_AXI_ADDR_WIDTH >= 18 to cover 0x00000..0x1FFFF.
// ============================================================================
module CGLA_AXI4_Lite_Wrapper #(
    parameter C_S_AXI_ADDR_WIDTH = 18,
    parameter C_S_AXI_DATA_WIDTH = 32
)(
    input  wire                            S_AXI_ACLK,
    input  wire                            S_AXI_ARESETN,

    input  wire [C_S_AXI_ADDR_WIDTH-1:0]   S_AXI_AWADDR,
    input  wire                            S_AXI_AWVALID,
    output wire                            S_AXI_AWREADY,

    input  wire [C_S_AXI_DATA_WIDTH-1:0]   S_AXI_WDATA,
    input  wire [(C_S_AXI_DATA_WIDTH/8)-1:0] S_AXI_WSTRB,
    input  wire                            S_AXI_WVALID,
    output wire                            S_AXI_WREADY,

    output reg  [1:0]                      S_AXI_BRESP,
    output reg                             S_AXI_BVALID,
    input  wire                            S_AXI_BREADY,

    input  wire [C_S_AXI_ADDR_WIDTH-1:0]   S_AXI_ARADDR,
    input  wire                            S_AXI_ARVALID,
    output wire                            S_AXI_ARREADY,

    output reg  [C_S_AXI_DATA_WIDTH-1:0]   S_AXI_RDATA,
    output reg  [1:0]                      S_AXI_RRESP,
    output reg                             S_AXI_RVALID,
    input  wire                            S_AXI_RREADY
);

    // ================================================================
    // Write-channel holding registers
    // ================================================================
    reg [C_S_AXI_ADDR_WIDTH-1:0] awaddr_r;
    reg [C_S_AXI_DATA_WIDTH-1:0] wdata_r;
    reg                          aw_hold_valid_r;
    reg                          w_hold_valid_r;

    wire write_fire_w;

    assign S_AXI_AWREADY = !aw_hold_valid_r && !S_AXI_BVALID;
    assign S_AXI_WREADY  = !w_hold_valid_r  && !S_AXI_BVALID;

    assign write_fire_w = aw_hold_valid_r && w_hold_valid_r && !S_AXI_BVALID;

    // ================================================================
    // Internal CGLA Core bus
    // ================================================================
    wire        core_w_ready_w;
    wire [31:0] core_r_data_w;
    wire        core_r_data_valid_w;
    wire        core_r_ready_w;

    wire [31:0] core_w_addr_w;
    wire [31:0] core_r_addr_w;

    assign core_w_addr_w = {{(32-C_S_AXI_ADDR_WIDTH){1'b0}}, awaddr_r};
    assign core_r_addr_w = {{(32-C_S_AXI_ADDR_WIDTH){1'b0}}, S_AXI_ARADDR};

    // CGLA_Core accepts a full 32-bit word transaction. The current software
    // flow only uses full-word AXI writes, therefore WSTRB is informational.
    wire unused_wstrb_w = &S_AXI_WSTRB;

    CGLA_Core u_CGLA_Core (
        .CLK            (S_AXI_ACLK),
        .RST            (S_AXI_ARESETN),
        .w_valid_i      (write_fire_w),
        .w_addr_i       (core_w_addr_w),
        .w_data_i       (wdata_r),
        .w_ready_o      (core_w_ready_w),
        .r_valid_i      (S_AXI_ARVALID && S_AXI_ARREADY),
        .r_addr_i       (core_r_addr_w),
        .r_data_o       (core_r_data_w),
        .r_data_valid_o (core_r_data_valid_w),
        .r_ready_o      (core_r_ready_w)
    );

    // Prevent unused-signal warnings in lint/synthesis reports.
    wire unused_core_ready_w = core_w_ready_w & core_r_ready_w & unused_wstrb_w;

    // ================================================================
    // AXI write transaction handling
    // ================================================================
    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            awaddr_r        <= {C_S_AXI_ADDR_WIDTH{1'b0}};
            wdata_r         <= {C_S_AXI_DATA_WIDTH{1'b0}};
            aw_hold_valid_r <= 1'b0;
            w_hold_valid_r  <= 1'b0;
            S_AXI_BRESP     <= 2'b00;
            S_AXI_BVALID    <= 1'b0;
        end else begin
            if (S_AXI_AWVALID && S_AXI_AWREADY) begin
                awaddr_r        <= S_AXI_AWADDR;
                aw_hold_valid_r <= 1'b1;
            end

            if (S_AXI_WVALID && S_AXI_WREADY) begin
                wdata_r        <= S_AXI_WDATA;
                w_hold_valid_r <= 1'b1;
            end

            if (write_fire_w) begin
                aw_hold_valid_r <= 1'b0;
                w_hold_valid_r  <= 1'b0;
                S_AXI_BRESP     <= 2'b00; // OKAY
                S_AXI_BVALID    <= 1'b1;
            end else if (S_AXI_BVALID && S_AXI_BREADY) begin
                S_AXI_BVALID <= 1'b0;
            end
        end
    end

    // ================================================================
    // AXI read transaction handling
    // ================================================================
    reg read_wait_r;

    assign S_AXI_ARREADY = !read_wait_r && !S_AXI_RVALID;

    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            read_wait_r <= 1'b0;
            S_AXI_RDATA <= {C_S_AXI_DATA_WIDTH{1'b0}};
            S_AXI_RRESP <= 2'b00;
            S_AXI_RVALID <= 1'b0;
        end else begin
            if (S_AXI_ARVALID && S_AXI_ARREADY)
                read_wait_r <= 1'b1;

            if (core_r_data_valid_w) begin
                S_AXI_RDATA  <= core_r_data_w;
                S_AXI_RRESP  <= 2'b00; // OKAY
                S_AXI_RVALID <= 1'b1;
                read_wait_r  <= 1'b0;
            end else if (S_AXI_RVALID && S_AXI_RREADY) begin
                S_AXI_RVALID <= 1'b0;
            end
        end
    end

endmodule
