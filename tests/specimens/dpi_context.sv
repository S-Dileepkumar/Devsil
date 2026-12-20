// T-017 Phase E specimen: DPI-C context function
// IEEE 1800-2017 §35 DPI-C — context function (full svScope access)
module dpi_context;
    import "DPI-C" context function string dpi_greet(string name);

    string greeting;
    initial begin
        greeting = dpi_greet("DevSil");
        $display("Greeting: %s", greeting);
        #10;
        $finish;
    end
endmodule
