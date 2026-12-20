// OpenTitan-style TileLink-UL interface with modports
interface tlul_if #(parameter int DW = 32) (input logic clk_i, input logic rst_ni);
    import prim_pkg::*;
    tl_h2d_t h2d;
    logic [DW-1:0] rdata;
    logic          rvalid;

    modport host   (input clk_i, rst_ni, rdata, rvalid, output h2d);
    modport device (input clk_i, rst_ni, h2d, output rdata, rvalid);
endinterface
