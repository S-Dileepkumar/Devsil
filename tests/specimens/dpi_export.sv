// T-017 Phase E specimen: DPI-C export path
// IEEE 1800-2017 §35 DPI-C — export "DPI-C" function
// SV exports a function that C code can call back (through the DPI runtime)
module dpi_export;
    // Export an SV function to DPI-C
    export "DPI-C" function dpi_result_from_sv;

    logic [31:0] result;
    initial begin
        result = 0;
        // The C side calls the exported SV function (dpi_result_from_sv)
        // via the DPI runtime. For MVP, we call the C-side wrapper directly
        // which doubles back through the export path.
        result = dpi_export_double(21);  // expect 42
        #10;
        $finish;
    end

    // Import a C function that calls the exported SV function back
    import "DPI-C" pure function int dpi_export_double(int input);

    // The exported function (visible to C through DPI)
    function integer dpi_result_from_sv(input integer x);
        dpi_result_from_sv = x * 2;
    endfunction
endmodule
