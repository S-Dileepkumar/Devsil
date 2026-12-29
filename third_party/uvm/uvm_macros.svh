// Clean-room IEEE 1800.2-2017 UVM macros for DevSil elaboration & frontend support
`ifndef DEVSIL_UVM_MACROS_SVH
`define DEVSIL_UVM_MACROS_SVH

`define uvm_component_utils(T) \
    typedef uvm_component_registry#(T) type_id; \
    static function string get_type_name(); return `"T`"; endfunction

`define uvm_component_param_utils(T) \
    typedef uvm_component_registry#(T) type_id;

`define uvm_object_utils(T) \
    typedef uvm_object_registry#(T) type_id; \
    static function string get_type_name(); return `"T`"; endfunction

`define uvm_object_param_utils(T) \
    typedef uvm_object_registry#(T) type_id;

`define uvm_declare_p_sequencer(SEQUENCER) \
    SEQUENCER p_sequencer; \
    virtual function void m_set_p_sequencer(); \
        void'($cast(p_sequencer, m_sequencer)); \
    endfunction

`define uvm_component_utils_begin(T) `uvm_component_utils(T)
`define uvm_component_utils_end
`define uvm_object_utils_begin(T) `uvm_object_utils(T)
`define uvm_object_utils_end

`define uvm_field_int(ARG, FLAG)
`define uvm_field_array_int(ARG, FLAG)
`define uvm_field_object(ARG, FLAG)
`define uvm_field_string(ARG, FLAG)
`define uvm_field_enum(T, ARG, FLAG)

`define uvm_info(ID, MSG, VERBOSITY) \
    $display("[%0t] [UVM_INFO] %s: %s", $time, ID, MSG);

`define uvm_warning(ID, MSG) \
    $display("[%0t] [UVM_WARNING] %s: %s", $time, ID, MSG);

`define uvm_error(ID, MSG) \
    $error("[%0t] [UVM_ERROR] %s: %s", $time, ID, MSG);

`define uvm_fatal(ID, MSG) \
    $fatal(1, "[%0t] [UVM_FATAL] %s: %s", $time, ID, MSG);

`define uvm_create(REQ) \
    REQ = new();

`define uvm_send(SEQ) \
    begin void'(SEQ); end

`define uvm_rand_send(SEQ) \
    begin void'(SEQ.randomize()); end

`define uvm_do(REQ) \
    begin `uvm_create(REQ) end

`define uvm_do_with(REQ, CONSTRAINTS) \
    begin `uvm_create(REQ) void'(REQ.randomize() with CONSTRAINTS); end

`define uvm_do_on(REQ, SEQR) \
    begin `uvm_create(REQ) end

`define uvm_do_on_with(REQ, SEQR, CONSTRAINTS) \
    begin `uvm_create(REQ) void'(REQ.randomize() with CONSTRAINTS); end

`endif
