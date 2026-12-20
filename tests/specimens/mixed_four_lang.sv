// T-017 Phase E specimen: mixed 4-language design
// .sv (top) + .v (child) + .c (DPI import) + .cpp (context)
module mixed_four_lang;
    // Import C function (pure, 2-state)
    import "DPI-C" pure function int dpi_adder(int a, int b);

    // Import C++ context function
    import "DPI-C" context function string dpi_greet(string name);

    logic [31:0] sum_result;
    logic [31:0] mult_result;
    string greeting;

    // Instance of Verilog-1364 child module
    dpi_mixed_sub u_sub(
        .a(8'd3),
        .b(8'd4),
        .y(mult_result[7:0])
    );

    initial begin
        sum_result = 0;
        greeting = "";

        // Call DPI-C pure function (from dpi_adder.c)
        sum_result = dpi_adder(1, 2);  // expect 3

        // Call DPI-C context function (from dpi_context.cpp)
        greeting = dpi_greet("mixed");

        #10;
        if (mult_result != 12) $error("multiplication failed: %0d", mult_result);
        if (sum_result != 3) $error("DPI adder failed: %0d", sum_result);

        $display("Mixed 4-lang: sum=%0d, mult=%0d, greeting=%s",
                 sum_result, mult_result, greeting);
        #10;
        $finish;
    end
endmodule
