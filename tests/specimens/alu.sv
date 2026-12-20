module alu (
    input  wire [7:0] a,
    input  wire [7:0] b,
    input  wire [1:0] op,
    output wire [8:0] result
);
    assign result =
        (op == 2'b00) ? {1'b0, a + b} :
        (op == 2'b01) ? {1'b0, a - b} :
        (op == 2'b10) ? {1'b0, a & b} :
                        {1'b1, 8'hFF};
endmodule
