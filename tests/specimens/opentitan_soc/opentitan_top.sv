// OpenTitan-style parameterized SoC top with generate loop & package import
module opentitan_top #(
    parameter int NumCores = 2
) (
    input  logic        clk_i,
    input  logic        rst_ni,
    output logic [31:0] irq_o
);
    import prim_pkg::*;

    tlul_if #(DW) u_tlul (.clk_i(clk_i), .rst_ni(rst_ni));

    logic [NumCores-1:0] core_done;

    generate
        for (genvar g = 0; g < NumCores; g++) begin : gen_cores
            always_ff @(posedge clk_i or negedge rst_ni) begin
                if (!rst_ni) begin
                    core_done[g] <= 1'b0;
                end else begin
                    core_done[g] <= 1'b1;
                end
            end
        end
    endgenerate

    assign irq_o = {{(32-NumCores){1'b0}}, core_done};
endmodule
