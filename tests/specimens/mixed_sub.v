// T-010 — mixed-language specimen: Verilog submodule (plain Verilog-2001
// style, intentionally no SV features) used by mixed_top.sv.
module mixed_sub (
    input  wire [7:0] a,
    input  wire [7:0] b,
    output wire [7:0] out
);
    wire [7:0] anded;
    assign anded = a & b;
    assign out = anded | 8'h01;
endmodule
