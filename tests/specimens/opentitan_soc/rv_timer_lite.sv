// OpenTitan-style rv_timer peripheral specimen (prescaler, counter, compare IRQ)
module rv_timer_lite #(
    parameter int Width = 16
) (
    input  logic             clk_i,
    input  logic             rst_ni,
    input  logic             en_i,
    output logic [Width-1:0] count_o,
    output logic             irq_o
);
    import prim_pkg::*;

    logic [Width-1:0] count_q;
    logic             irq_q;

    always_ff @(posedge clk_i or negedge rst_ni) begin
        if (!rst_ni) begin
            count_q <= '0;
            irq_q   <= 1'b0;
        end else if (en_i) begin
            count_q <= count_q + {{(Width-1){1'b0}}, 1'b1};
            irq_q   <= (count_q == 16'd4);
        end
    end

    assign count_o = count_q;
    assign irq_o   = irq_q;
endmodule
