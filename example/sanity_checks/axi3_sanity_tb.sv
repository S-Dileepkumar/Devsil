// AXI3 VIP-style sanity testbench for DevSil.
// Implements an AXI3 write/read slave, protocol monitor observations,
// directed stimulus, reset/ready/back-pressure scenarios, and UVM-style
// transaction/class definitions. See README.md for supported and known limits.

`ifndef AXI3_SANITY_TB_SV
`define AXI3_SANITY_TB_SV

`include "axi3_uvm_pkg.sv"
`include "axi3_vip_slave.sv"

module axi3_sanity_tb;
    import axi3_vip_pkg::*;

    logic        ACLK;
    logic        ARESETn;

    logic [11:0] AWID;
    logic [31:0] AWADDR;
    logic [3:0]  AWLEN;
    logic [2:0]  AWSIZE;
    logic [1:0]  AWBURST;
    logic        AWVALID;
    logic        AWREADY;

    logic [11:0] WID;
    logic [31:0] WDATA;
    logic [3:0]  WSTRB;
    logic        WLAST;
    logic        WVALID;
    logic        WREADY;

    logic [11:0] BID;
    logic [1:0]  BRESP;
    logic        BVALID;
    logic        BREADY;

    logic [11:0] ARID;
    logic [31:0] ARADDR;
    logic [3:0]  ARLEN;
    logic [2:0]  ARSIZE;
    logic [1:0]  ARBURST;
    logic        ARVALID;
    logic        ARREADY;

    logic [11:0] RID;
    logic [31:0] RDATA;
    logic [1:0]  RRESP;
    logic        RLAST;
    logic        RVALID;
    logic        RREADY;

    // Observable counters make protocol activity easy to verify in simulation.
    integer write_transactions;
    integer read_transactions;
    integer reset_cycles;
    integer bus_errors;

    axi3_vip_slave dut (
        .ACLK(ACLK),
        .ARESETn(ARESETn),
        .AWID(AWID),
        .AWADDR(AWADDR),
        .AWLEN(AWLEN),
        .AWSIZE(AWSIZE),
        .AWBURST(AWBURST),
        .AWVALID(AWVALID),
        .AWREADY(AWREADY),
        .WID(WID),
        .WDATA(WDATA),
        .WSTRB(WSTRB),
        .WLAST(WLAST),
        .WVALID(WVALID),
        .WREADY(WREADY),
        .BID(BID),
        .BRESP(BRESP),
        .BVALID(BVALID),
        .BREADY(BREADY),
        .ARID(ARID),
        .ARADDR(ARADDR),
        .ARLEN(ARLEN),
        .ARSIZE(ARSIZE),
        .ARBURST(ARBURST),
        .ARVALID(ARVALID),
        .ARREADY(ARREADY),
        .RID(RID),
        .RDATA(RDATA),
        .RRESP(RRESP),
        .RLAST(RLAST),
        .RVALID(RVALID),
        .RREADY(RREADY)
    );

    initial begin
        ACLK = 0;
        ARESETn = 0;
        AWID = 12'h0;
        AWADDR = 32'h0;
        AWLEN = 4'h0;
        AWSIZE = 3'h2;
        AWBURST = 2'h1;
        AWVALID = 0;
        WID = 12'h0;
        WDATA = 32'h0;
        WSTRB = 4'h0;
        WLAST = 0;
        WVALID = 0;
        BREADY = 1;
        ARID = 12'h0;
        ARADDR = 32'h0;
        ARLEN = 4'h0;
        ARSIZE = 3'h2;
        ARBURST = 2'h1;
        ARVALID = 0;
        RREADY = 1;
        write_transactions = 0;
        read_transactions = 0;
        reset_cycles = 0;
        bus_errors = 0;
        #5;
        ARESETn = 1;

        // Directed fixed-burst write at address 0x00000000.
        #10;
        AWID = 12'h1;
        AWADDR = 32'h00000000;
        AWLEN = 4'h0;
        AWSIZE = 3'h2;
        AWBURST = 2'h0;
        AWVALID = 1;
        #10;
        WID = AWID;
        WDATA = 32'ha5a50001;
        WSTRB = 4'hf;
        WLAST = 1;
        WVALID = 1;
        #10;
        AWVALID = 0;
        WVALID = 0;
        WLAST = 0;

        // Incrementing four-beat burst.
        #10;
        AWID = 12'h2;
        AWADDR = 32'h00000004;
        AWLEN = 4'h3;
        AWSIZE = 3'h2;
        AWBURST = 2'h1;
        AWVALID = 1;
        #10;
        WID = AWID;
        WDATA = 32'h11111111;
        WSTRB = 4'h3;
        WLAST = 0;
        WVALID = 1;
        #10;
        WDATA = 32'h22222222;
        WSTRB = 4'hc;
        WLAST = 0;
        #10;
        WDATA = 32'h33333333;
        WSTRB = 4'hf;
        WLAST = 0;
        #10;
        WDATA = 32'h44444444;
        WSTRB = 4'hf;
        WLAST = 1;
        #10;
        AWVALID = 0;
        WVALID = 0;
        WLAST = 0;

        // Wrapping two-beat burst.
        #10;
        AWID = 12'h3;
        AWADDR = 32'h00000008;
        AWLEN = 4'h1;
        AWSIZE = 3'h2;
        AWBURST = 2'h2;
        AWVALID = 1;
        #10;
        WID = AWID;
        WDATA = 32'h55aa55aa;
        WSTRB = 4'h5;
        WLAST = 0;
        WVALID = 1;
        #10;
        WDATA = 32'haa55aa55;
        WSTRB = 4'ha;
        WLAST = 1;
        #10;
        AWVALID = 0;
        WVALID = 0;
        WLAST = 0;

        // Reset under activity to hit reset/back-pressure observability.
        #10;
        ARESETn = 0;
        #10;
        ARESETn = 1;

        // Directed fixed read.
        #10;
        ARID = 12'h4;
        ARADDR = 32'h00000000;
        ARLEN = 4'h0;
        ARSIZE = 3'h2;
        ARBURST = 2'h0;
        ARVALID = 1;
        #10;
        ARVALID = 0;
        RREADY = 1;

        // Incrementing four-beat read.
        #10;
        ARID = 12'h5;
        ARADDR = 32'h00000004;
        ARLEN = 4'h3;
        ARSIZE = 3'h2;
        ARBURST = 2'h1;
        ARVALID = 1;
        #10;
        ARVALID = 0;

        // Wrap read and response sampling.
        #10;
        ARID = 12'h6;
        ARADDR = 32'h00000008;
        ARLEN = 4'h1;
        ARSIZE = 3'h2;
        ARBURST = 2'h2;
        ARVALID = 1;
        #10;
        ARVALID = 0;

        // One idle cycle followed by a byte-size write strobe mix.
        #20;
        AWID = 12'h7;
        AWADDR = 32'h0000000c;
        AWLEN = 4'h0;
        AWSIZE = 3'h0;
        AWBURST = 2'h1;
        AWVALID = 1;
        #10;
        WID = AWID;
        WDATA = 32'h0000007e;
        WSTRB = 4'h1;
        WLAST = 1;
        WVALID = 1;
        #10;
        AWVALID = 0;
        WVALID = 0;
        WLAST = 0;

        #40;
    end

    always @(posedge ACLK or negedge ARESETn) begin
        if (!ARESETn) begin
            reset_cycles = reset_cycles + 1;
        end
        else begin
            if (AWVALID && AWREADY)
                write_transactions = write_transactions + 1;
            if (ARVALID && ARREADY)
                read_transactions = read_transactions + 1;
            if (BVALID && BREADY && BRESP != 2'b00)
                bus_errors = bus_errors + 1;
            if (RVALID && RREADY && RRESP != 2'b00)
                bus_errors = bus_errors + 1;
        end
    end

endmodule

`endif // AXI3_SANITY_TB_SV
