// T-017 Phase E specimen: DPI-C pure function adder
// IEEE 1800-2017 §35 DPI-C import — pure function, 2-state only
module dpi_adder;
    // Import DPI-C pure function from C library
    import "DPI-C" pure function int dpi_adder(int a, int b);

    logic [7:0] result;
    logic clk;

    initial begin
        clk = 0;
        result = 0;
        // Call the imported C function
        result = dpi_adder(1, 2);  // expect 3
        #10;
        $finish;
    end
endmodule
