// Ring oscillator with cycle guard — classic infinite-loop risk specimen
module ring_osc_guard (
    input  wire clk,
    input  wire en,
    output wire osc
);
    logic [3:0] ring;
    always @(posedge clk) begin
        if (en)
            ring <= {ring[2:0], ~ring[3]};
    end
    assign osc = ring[3];
endmodule
