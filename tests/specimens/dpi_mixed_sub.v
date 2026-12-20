// T-017 Phase E specimen: Verilog-1364 child module (IEEE 1364-2005)
module dpi_mixed_sub(
    input [7:0] a,
    input [7:0] b,
    output [7:0] y
);
    assign y = a * b;
endmodule
