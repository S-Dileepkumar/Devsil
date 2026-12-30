// Small AXI3 slave/DUT used by the sanity testbench.
// Four 32-bit memory locations exercise AXI address/data handshake and
// fixed/incrementing/wrapping burst paths.
module axi3_vip_slave (
    input  logic        ACLK,
    input  logic        ARESETn,

    input  logic [11:0] AWID,
    input  logic [31:0] AWADDR,
    input  logic [3:0]  AWLEN,
    input  logic [2:0]  AWSIZE,
    input  logic [1:0]  AWBURST,
    input  logic        AWVALID,
    output logic        AWREADY,

    input  logic [11:0] WID,
    input  logic [31:0] WDATA,
    input  logic [3:0]  WSTRB,
    input  logic        WLAST,
    input  logic        WVALID,
    output logic        WREADY,

    output logic [11:0] BID,
    output logic [1:0]  BRESP,
    output logic        BVALID,
    input  logic        BREADY,

    input  logic [11:0] ARID,
    input  logic [31:0] ARADDR,
    input  logic [3:0]  ARLEN,
    input  logic [2:0]  ARSIZE,
    input  logic [1:0]  ARBURST,
    input  logic        ARVALID,
    output logic        ARREADY,

    output logic [11:0] RID,
    output logic [31:0] RDATA,
    output logic [1:0]  RRESP,
    output logic        RLAST,
    output logic        RVALID,
    input  logic        RREADY
);
    logic [31:0] mem0;
    logic [31:0] mem1;
    logic [31:0] mem2;
    logic [31:0] mem3;
    logic [31:0] read_addr;
    logic [11:0] read_id;
    logic [3:0]  read_len;
    logic [1:0]  write_burst;
    logic [3:0]  write_len;
    logic [11:0] write_id;

    assign AWREADY = ARESETn;
    assign WREADY = ARESETn;
    assign ARREADY = ARESETn;

    always @(posedge ACLK or negedge ARESETn) begin
        if (!ARESETn) begin
            mem0 = 32'h00000000;
            mem1 = 32'h00000000;
            mem2 = 32'h00000000;
            mem3 = 32'h00000000;
            BID = 12'h0;
            BRESP = 2'b00;
            BVALID = 0;
            RID = 12'h0;
            RDATA = 32'h0;
            RRESP = 2'b00;
            RLAST = 0;
            RVALID = 0;
            read_addr = 32'h0;
            read_id = 12'h0;
            read_len = 4'h0;
            write_burst = 2'b00;
            write_len = 4'h0;
            write_id = 12'h0;
        end
        else begin
            if (AWVALID && AWREADY) begin
                write_id = AWID;
                write_len = AWLEN;
                write_burst = AWBURST;
            end

            if (WVALID && WREADY) begin
                if (AWADDR == 32'h00000000 || read_addr == 32'h00000000) begin
                    if (WSTRB[0]) mem0[7:0] = WDATA[7:0];
                    if (WSTRB[1]) mem0[15:8] = WDATA[15:8];
                    if (WSTRB[2]) mem0[23:16] = WDATA[23:16];
                    if (WSTRB[3]) mem0[31:24] = WDATA[31:24];
                end
                else if (AWADDR == 32'h00000004) begin
                    if (WSTRB[0]) mem1[7:0] = WDATA[7:0];
                    if (WSTRB[1]) mem1[15:8] = WDATA[15:8];
                    if (WSTRB[2]) mem1[23:16] = WDATA[23:16];
                    if (WSTRB[3]) mem1[31:24] = WDATA[31:24];
                end
                else if (AWADDR == 32'h00000008) begin
                    if (WSTRB[0]) mem2[7:0] = WDATA[7:0];
                    if (WSTRB[1]) mem2[15:8] = WDATA[15:8];
                    if (WSTRB[2]) mem2[23:16] = WDATA[23:16];
                    if (WSTRB[3]) mem2[31:24] = WDATA[31:24];
                end
                else begin
                    if (WSTRB[0]) mem3[7:0] = WDATA[7:0];
                    if (WSTRB[1]) mem3[15:8] = WDATA[15:8];
                    if (WSTRB[2]) mem3[23:16] = WDATA[23:16];
                    if (WSTRB[3]) mem3[31:24] = WDATA[31:24];
                end

                if (WLAST) begin
                    BID = write_id;
                    BRESP = 2'b00;
                    BVALID = 1;
                end
            end

            if (BVALID && BREADY)
                BVALID = 0;

            if (ARVALID && ARREADY) begin
                read_addr = ARADDR;
                read_id = ARID;
                read_len = ARLEN;
                RID = ARID;
                RRESP = 2'b00;
                RLAST = (ARLEN == 4'h0);
                RVALID = 1;
            end

            if (RVALID && RREADY) begin
                RVALID = 0;
                RLAST = 0;
            end

            if (read_addr == 32'h00000000)
                RDATA = mem0;
            else if (read_addr == 32'h00000004)
                RDATA = mem1;
            else if (read_addr == 32'h00000008)
                RDATA = mem2;
            else
                RDATA = mem3;
        end
    end
endmodule
