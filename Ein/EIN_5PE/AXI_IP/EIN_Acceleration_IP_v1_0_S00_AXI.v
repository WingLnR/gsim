`timescale 1 ns / 1 ps

	module EIN_Acceleration_IP_v1_0_S00_AXI #
	(
		// Users to add parameters here

		parameter integer DATA_W	= 32,
		parameter integer FRAC_W	= 30,

		// User parameters ends
		// Do not modify the parameters beyond this line

		// Width of S_AXI data bus
		parameter integer C_S_AXI_DATA_WIDTH	= 32,
		// Width of S_AXI address bus
		parameter integer C_S_AXI_ADDR_WIDTH	= 14
	)
	(
		// Users to add ports here

		// User ports ends
		// Do not modify the ports beyond this line

		// Global Clock Signal
		input wire  S_AXI_ACLK,
		// Global Reset Signal. This Signal is Active LOW
		input wire  S_AXI_ARESETN,
		// Write address (issued by master, acceped by Slave)
		input wire [C_S_AXI_ADDR_WIDTH-1 : 0] S_AXI_AWADDR,
		// Write channel Protection type. This signal indicates the
    		// privilege and security level of the transaction, and whether
    		// the transaction is a data access or an instruction access.
		input wire [2 : 0] S_AXI_AWPROT,
		// Write address valid. This signal indicates that the master signaling
    		// valid write address and control information.
		input wire  S_AXI_AWVALID,
		// Write address ready. This signal indicates that the slave is ready
    		// to accept an address and associated control signals.
		output wire  S_AXI_AWREADY,
		// Write data (issued by master, acceped by Slave) 
		input wire [C_S_AXI_DATA_WIDTH-1 : 0] S_AXI_WDATA,
		// Write strobes. This signal indicates which byte lanes hold
    		// valid data. There is one write strobe bit for each eight
    		// bits of the write data bus.    
		input wire [(C_S_AXI_DATA_WIDTH/8)-1 : 0] S_AXI_WSTRB,
		// Write valid. This signal indicates that valid write
    		// data and strobes are available.
		input wire  S_AXI_WVALID,
		// Write ready. This signal indicates that the slave
    		// can accept the write data.
		output wire  S_AXI_WREADY,
		// Write response. This signal indicates the status
    		// of the write transaction.
		output wire [1 : 0] S_AXI_BRESP,
		// Write response valid. This signal indicates that the channel
    		// is signaling a valid write response.
		output wire  S_AXI_BVALID,
		// Response ready. This signal indicates that the master
    		// can accept a write response.
		input wire  S_AXI_BREADY,
		// Read address (issued by master, acceped by Slave)
		input wire [C_S_AXI_ADDR_WIDTH-1 : 0] S_AXI_ARADDR,
		// Protection type. This signal indicates the privilege
    		// and security level of the transaction, and whether the
    		// transaction is a data access or an instruction access.
		input wire [2 : 0] S_AXI_ARPROT,
		// Read address valid. This signal indicates that the channel
    		// is signaling valid read address and control information.
		input wire  S_AXI_ARVALID,
		// Read address ready. This signal indicates that the slave is
    		// ready to accept an address and associated control signals.
		output wire  S_AXI_ARREADY,
		// Read data (issued by slave)
		output wire [C_S_AXI_DATA_WIDTH-1 : 0] S_AXI_RDATA,
		// Read response. This signal indicates the status of the
    		// read transfer.
		output wire [1 : 0] S_AXI_RRESP,
		// Read valid. This signal indicates that the channel is
    		// signaling the required read data.
		output wire  S_AXI_RVALID,
		// Read ready. This signal indicates that the master can
    		// accept the read data and response information.
		input wire  S_AXI_RREADY
	);

	// AXI4LITE signals
	reg [C_S_AXI_ADDR_WIDTH-1 : 0] 	axi_awaddr;
	reg  	axi_awready;
	reg  	axi_wready;
	reg [1 : 0] 	axi_bresp;
	reg  	axi_bvalid;
	reg [C_S_AXI_ADDR_WIDTH-1 : 0] 	axi_araddr;
	reg  	axi_arready;
	reg [C_S_AXI_DATA_WIDTH-1 : 0] 	axi_rdata;
	reg [1 : 0] 	axi_rresp;
	reg  	axi_rvalid;

	// Handshake of one accepted write / one accepted read
	wire	 slv_reg_wren;
	wire	 slv_reg_rden;
	reg	 aw_en;

	// Read in progress inside EIN_Core
	reg	 rd_wait_r;
	reg	 rd_data_r;
	wire	 rd_busy_w;

	// I/O Connections assignments

	assign S_AXI_AWREADY	= axi_awready;
	assign S_AXI_WREADY	= axi_wready;
	assign S_AXI_BRESP	= axi_bresp;
	assign S_AXI_BVALID	= axi_bvalid;
	assign S_AXI_ARREADY	= axi_arready;
	assign S_AXI_RDATA	= axi_rdata;
	assign S_AXI_RRESP	= axi_rresp;
	assign S_AXI_RVALID	= axi_rvalid;
	// Implement axi_awready generation
	// axi_awready is asserted for one S_AXI_ACLK clock cycle when both
	// S_AXI_AWVALID and S_AXI_WVALID are asserted. axi_awready is
	// de-asserted when reset is low.

	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      axi_awready <= 1'b0;
	      aw_en <= 1'b1;
	    end 
	  else
	    begin    
	      if (~axi_awready && S_AXI_AWVALID && S_AXI_WVALID && aw_en)
	        begin
	          // slave is ready to accept write address when 
	          // there is a valid write address and write data
	          // on the write address and data bus. This design 
	          // expects no outstanding transactions. 
	          axi_awready <= 1'b1;
	          aw_en <= 1'b0;
	        end
	        else if (S_AXI_BREADY && axi_bvalid)
	            begin
	              aw_en <= 1'b1;
	              axi_awready <= 1'b0;
	            end
	      else           
	        begin
	          axi_awready <= 1'b0;
	        end
	    end 
	end       

	// Implement axi_awaddr latching
	// This process is used to latch the address when both 
	// S_AXI_AWVALID and S_AXI_WVALID are valid. 

	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      axi_awaddr <= 0;
	    end 
	  else
	    begin    
	      if (~axi_awready && S_AXI_AWVALID && S_AXI_WVALID && aw_en)
	        begin
	          // Write Address latching 
	          axi_awaddr <= S_AXI_AWADDR;
	        end
	    end 
	end       

	// Implement axi_wready generation
	// axi_wready is asserted for one S_AXI_ACLK clock cycle when both
	// S_AXI_AWVALID and S_AXI_WVALID are asserted. axi_wready is 
	// de-asserted when reset is low. 

	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      axi_wready <= 1'b0;
	    end 
	  else
	    begin    
	      if (~axi_wready && S_AXI_WVALID && S_AXI_AWVALID && aw_en )
	        begin
	          // slave is ready to accept write data when 
	          // there is a valid write address and write data
	          // on the write address and data bus. This design 
	          // expects no outstanding transactions. 
	          axi_wready <= 1'b1;
	        end
	      else
	        begin
	          axi_wready <= 1'b0;
	        end
	    end 
	end       

	// One pulse per accepted write. Address and data go to EIN_Arbiter.
	assign slv_reg_wren = axi_wready && S_AXI_WVALID && axi_awready && S_AXI_AWVALID;

	// Implement write response logic generation
	// The write response and response valid signals are asserted by the slave 
	// when axi_wready, S_AXI_WVALID, axi_wready and S_AXI_WVALID are asserted.  
	// This marks the acceptance of address and indicates the status of 
	// write transaction.

	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      axi_bvalid  <= 0;
	      axi_bresp   <= 2'b0;
	    end 
	  else
	    begin    
	      if (axi_awready && S_AXI_AWVALID && ~axi_bvalid && axi_wready && S_AXI_WVALID)
	        begin
	          // indicates a valid write response is available
	          axi_bvalid <= 1'b1;
	          // OKAY, or SLVERR when the write is not a full 32-bit word
	          axi_bresp  <= (&S_AXI_WSTRB) ? 2'b00 : 2'b10;
	        end
	      else
	        begin
	          if (S_AXI_BREADY && axi_bvalid) 
	            //check if bready is asserted while bvalid is high) 
	            //(there is a possibility that bready is always asserted high)   
	            begin
	              axi_bvalid <= 1'b0; 
	            end  
	        end
	    end
	end   

	// Implement axi_arready generation
	// axi_arready is asserted for one S_AXI_ACLK clock cycle when
	// S_AXI_ARVALID is asserted and no other read is in progress.
	// The read address is latched at the same time.

	assign rd_busy_w = axi_arready || rd_wait_r || rd_data_r || axi_rvalid;

	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      axi_arready <= 1'b0;
	      axi_araddr  <= {C_S_AXI_ADDR_WIDTH{1'b0}};
	    end 
	  else
	    begin    
	      if (S_AXI_ARVALID && ~rd_busy_w)
	        begin
	          axi_arready <= 1'b1;
	          axi_araddr  <= S_AXI_ARADDR;
	        end
	      else
	        begin
	          axi_arready <= 1'b0;
	        end
	    end 
	end       

	// One pulse per accepted read
	assign slv_reg_rden = axi_arready && S_AXI_ARVALID;

	// Implement axi_rvalid generation
	// EIN_Core returns r_data_o two clock edges after r_addr_valid_i and
	// holds it for one cycle only:
	//   cycle N   : slv_reg_rden = 1
	//   cycle N+1 : rd_wait_r    = 1
	//   cycle N+2 : rd_data_r    = 1, r_data_o valid -> captured
	//   cycle N+3 : axi_rvalid   = 1, axi_rdata stable until S_AXI_RREADY
	always @( posedge S_AXI_ACLK )
	begin
	  if ( S_AXI_ARESETN == 1'b0 )
	    begin
	      rd_wait_r  <= 1'b0;
	      rd_data_r  <= 1'b0;
	      axi_rvalid <= 1'b0;
	      axi_rresp  <= 2'b0;
	      axi_rdata  <= {C_S_AXI_DATA_WIDTH{1'b0}};
	    end 
	  else
	    begin    
	      rd_wait_r <= slv_reg_rden;
	      rd_data_r <= rd_wait_r;

	      if (rd_data_r)
	        begin
	          axi_rvalid <= 1'b1;
	          axi_rresp  <= 2'b0; // 'OKAY' response
	          axi_rdata  <= r_data_o_w;
	        end   
	      else if (axi_rvalid && S_AXI_RREADY)
	        begin
	          axi_rvalid <= 1'b0;
	        end                
	    end
	end    

	// ================================================================
	// EIN_Core: AXI byte address / 4 = core word address
	// ================================================================
	localparam W_ADDR_BITS = 9;
	localparam R_ADDR_BITS = 12;

	wire                    w_addr_valid_i_w;
	wire [31:0]             w_data_i_w;
	wire [W_ADDR_BITS-1:0]  w_addr_i_w;

	wire                    r_addr_valid_i_w;
	wire [R_ADDR_BITS-1:0]  r_addr_i_w;
	wire [31:0]             r_data_o_w;

	// Only full words inside the write map (byte address below 0x800)
	assign w_addr_valid_i_w = slv_reg_wren && (&S_AXI_WSTRB) &&
	                          (axi_awaddr[C_S_AXI_ADDR_WIDTH-1:W_ADDR_BITS+2] == 0);
	assign w_data_i_w       = S_AXI_WDATA;
	assign w_addr_i_w       = axi_awaddr[2 +: W_ADDR_BITS];

	assign r_addr_valid_i_w = slv_reg_rden;
	assign r_addr_i_w       = axi_araddr[2 +: R_ADDR_BITS];

	EIN_Core #(
	    .DATA_W         (DATA_W),
	    .FRAC_W         (FRAC_W),
	    .W_ADDR_BITS    (W_ADDR_BITS),
	    .R_ADDR_BITS    (R_ADDR_BITS)
	) u_EIN_Core (
	    .CLK            (S_AXI_ACLK),
	    .RST            (S_AXI_ARESETN),

	    .w_addr_valid_i (w_addr_valid_i_w),
	    .w_data_i       (w_data_i_w),
	    .w_addr_i       (w_addr_i_w),

	    .r_addr_valid_i (r_addr_valid_i_w),
	    .r_addr_i       (r_addr_i_w),
	    .r_data_o       (r_data_o_w)
	);

	// Uncomment the next line after creating the ILA IP "ila_debug"
	// `define EIN_USE_ILA
	`ifdef EIN_USE_ILA
	ila_debug debug (
	    .clk    (S_AXI_ACLK),

	    .probe0 (w_addr_valid_i_w),     // 1 bit
	    .probe1 (w_data_i_w),           // 32 bits
	    .probe2 (w_addr_i_w),           // 9 bits

	    .probe3 (r_addr_valid_i_w),     // 1 bit
	    .probe4 (r_addr_i_w),           // 12 bits
	    .probe5 (r_data_o_w)            // 32 bits
	);
	`endif
	// User logic ends

	endmodule
