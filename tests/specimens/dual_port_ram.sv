module dual_port_ram #(
    parameter DEPTH = 16,
    parameter WIDTH = 8
) (
    input  wire                  clk,
    input  wire [31:0]           addr_a,
    input  wire [31:0]           data_a,
    input  wire                  we_a,
    output reg  [31:0]           q_a,
    input  wire [31:0]           addr_b,
    output wire [31:0]           q_b
);
    reg [31:0] mem [0:DEPTH-1];
    always @(posedge clk) begin
        if (we_a)
            mem[addr_a] <= data_a;
    end
    assign q_a = mem[addr_a];
    assign q_b = mem[addr_b];
endmodule
