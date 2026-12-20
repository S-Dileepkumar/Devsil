// T-007 feature: always_comb — pure combinational block performing a muxed arithmetic op
module always_comb_block (
    input  wire [7:0] a,
    input  wire [7:0] b,
    input  wire       sel,
    output reg  [8:0] out
);
    always_comb begin
        out = sel ? {1'b0, a + b} : {1'b1, a & b};
    end
endmodule
