// Test concatenation with 1'b0 and 1'b1 literals
// Tests literal extraction for 1-bit constants in concatenation context
module test_concat (
    input  wire [7:0] a,
    input  wire [7:0] b,
    input  wire       sel,
    output reg  [8:0] out
);
    always_comb begin
        out = sel ? {1'b0, a + b} : {1'b1, a & b};
    end
endmodule