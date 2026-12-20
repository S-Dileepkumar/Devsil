// T-007 feature: hierarchy — parent module instantiating two child modules with port connections
module hierarchy (
    input  wire [7:0] in,
    output wire [7:0] left_out,
    output wire [7:0] right_out
);
    child u_left   (.in(in),     .out(left_out));
    child u_right  (.in(~in),    .out(right_out));
endmodule

module child (
    input  wire [7:0] in,
    output wire [7:0] out
);
    assign out = in + 8'h01;
endmodule
