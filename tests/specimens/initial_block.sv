// T-007 feature: initial block — drives outputs to known values at t=0, consumed by an always_comb
module initial_block (
    output reg [7:0] seed,
    output reg [7:0] doubled
);
    initial begin
        seed = 8'h55;
    end
    always_comb begin
        doubled = seed + seed;
    end
endmodule
