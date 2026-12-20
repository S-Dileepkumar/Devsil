// T-010 — SystemVerilog top that instantiates the Verilog submodule
// (mixed_sub.v). Exercises Slang's mixed-language elaboration: one .sv file
// and one .v file compiled into a single unified IR with per-module language
// tags (SystemVerilog for mixed_top, Verilog for mixed_sub).
module mixed_top (
    input  logic [7:0] a,
    input  logic [7:0] b,
    output logic [7:0] out
);
    logic [7:0] sub_out;
    mixed_sub u_sub (.a(a), .b(b), .out(sub_out));
    assign out = sub_out;
endmodule
