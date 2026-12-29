// Clean-room IEEE 1800.2-2017 UVM base package for DevSil Slang elaboration
`ifndef DEVSIL_UVM_PKG_SV
`define DEVSIL_UVM_PKG_SV
package uvm_pkg;

    typedef enum { UVM_PASSIVE = 0, UVM_ACTIVE = 1 } uvm_active_passive_enum;
    typedef enum { UVM_NONE = 0, UVM_LOW = 100, UVM_MEDIUM = 200, UVM_HIGH = 300, UVM_FULL = 400 } uvm_verbosity;
    typedef enum { UVM_INFO = 0, UVM_WARNING = 1, UVM_ERROR = 2, UVM_FATAL = 3 } uvm_severity;
    typedef enum { UVM_BIN = 0, UVM_DEC = 1, UVM_UNSIGNED = 2, UVM_UNFORMAT2 = 3, UVM_UNFORMAT4 = 4, UVM_OCT = 5, UVM_HEX = 6, UVM_STRING = 7, UVM_NORADIX = 8 } uvm_radix_enum;
    typedef enum { UVM_SEQ_ARB_FIFO = 0, UVM_SEQ_ARB_WEIGHTED = 1, UVM_SEQ_ARB_RANDOM = 2, UVM_SEQ_ARB_STRICT_FIFO = 3, UVM_SEQ_ARB_STRICT_RANDOM = 4, UVM_SEQ_ARB_USER = 5 } uvm_sequencer_arb_mode;

    localparam int UVM_ALL_ON = 0;

    typedef class uvm_printer;
    typedef class uvm_comparer;

    class uvm_void;
    endclass

    class uvm_object extends uvm_void;
        string name;
        function new(string name = "");
            this.name = name;
        endfunction
        virtual function string get_name();
            return name;
        endfunction
        virtual function string get_full_name();
            return name;
        endfunction
        virtual function string get_type_name();
            return "uvm_object";
        endfunction
        virtual function void do_copy(uvm_object rhs);
        endfunction
        virtual function void do_print(uvm_printer printer);
        endfunction
        virtual function bit do_compare(uvm_object rhs, uvm_void comparer);
            return 1'b1;
        endfunction
        virtual function bit compare(uvm_object rhs, uvm_comparer comparer = null);
            return 1'b1;
        endfunction
        virtual function string sprint(uvm_printer printer = null);
            return name;
        endfunction
        virtual function void print(uvm_printer printer = null);
        endfunction
    endclass

    class uvm_comparer extends uvm_object;
        function new(string name = "uvm_comparer");
            super.new(name);
        endfunction
    endclass

    class uvm_printer extends uvm_object;
        function new(string name = "uvm_printer");
            super.new(name);
        endfunction
        virtual function void print_field(string name, logic [4095:0] value, int size, uvm_radix_enum radix = UVM_NORADIX);
        endfunction
        virtual function void print_string(string name, string value);
        endfunction
    endclass

    class uvm_phase extends uvm_object;
        function new(string name = "uvm_phase");
            super.new(name);
        endfunction
        virtual function void raise_objection(uvm_object obj = null, string description = "", int count = 1);
        endfunction
        virtual function void drop_objection(uvm_object obj = null, string description = "", int count = 1);
        endfunction
    endclass

    class uvm_component extends uvm_object;
        uvm_component parent;
        function new(string name = "", uvm_component parent = null);
            super.new(name);
            this.parent = parent;
        endfunction
        virtual function string get_full_name();
            if (parent == null || parent.get_name() == "uvm_top")
                return name;
            return {parent.get_full_name(), ".", name};
        endfunction
        virtual function void build_phase(uvm_phase phase);
        endfunction
        virtual function void connect_phase(uvm_phase phase);
        endfunction
        virtual function void end_of_elaboration_phase(uvm_phase phase);
        endfunction
        virtual function void start_of_simulation_phase(uvm_phase phase);
        endfunction
        virtual task run_phase(uvm_phase phase);
        endtask
        virtual function void extract_phase(uvm_phase phase);
        endfunction
        virtual function void check_phase(uvm_phase phase);
        endfunction
        virtual function void report_phase(uvm_phase phase);
        endfunction
        virtual function void final_phase(uvm_phase phase);
        endfunction
        virtual function void uvm_report_info(string id, string message, int verbosity = UVM_MEDIUM, string filename = "", int line = 0);
            $display("[%0t] [UVM_INFO] %s (%s): %s", $time, get_full_name(), id, message);
        endfunction
        virtual function void uvm_report_warning(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
            $display("[%0t] [UVM_WARNING] %s (%s): %s", $time, get_full_name(), id, message);
        endfunction
        virtual function void uvm_report_error(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
            $error("[%0t] [UVM_ERROR] %s (%s): %s", $time, get_full_name(), id, message);
        endfunction
        virtual function void uvm_report_fatal(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
            $fatal(1, "[%0t] [UVM_FATAL] %s (%s): %s", $time, get_full_name(), id, message);
        endfunction
    endclass

    class uvm_component_registry #(type T = uvm_component) extends uvm_object;
        static function T create(string name, uvm_component parent = null);
            T inst;
            inst = new(name, parent);
            return inst;
        endfunction
    endclass

    class uvm_object_registry #(type T = uvm_object) extends uvm_object;
        static function T create(string name = "");
            T inst;
            inst = new(name);
            return inst;
        endfunction
    endclass

    class uvm_sequence_item extends uvm_object;
        function new(string name = "uvm_sequence_item");
            super.new(name);
        endfunction
    endclass

    class uvm_sequence_base extends uvm_object;
        uvm_component m_sequencer;
        function new(string name = "uvm_sequence_base");
            super.new(name);
        endfunction
        virtual function uvm_component get_sequencer();
            return m_sequencer;
        endfunction
        virtual function void m_set_p_sequencer();
        endfunction
        virtual task body();
        endtask
        virtual task start(uvm_component sequencer);
            m_sequencer = sequencer;
            m_set_p_sequencer();
            body();
        endtask
        virtual task start_item(uvm_sequence_item item);
        endtask
        virtual task finish_item(uvm_sequence_item item);
        endtask
    endclass

    class uvm_sequence #(type REQ = uvm_sequence_item, type RSP = REQ) extends uvm_sequence_base;
        REQ req;
        RSP rsp;
        function new(string name = "uvm_sequence");
            super.new(name);
        endfunction
    endclass

    class uvm_sequencer_base extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
        virtual function void set_arbitration(uvm_sequencer_arb_mode val);
        endfunction
    endclass

    class uvm_seq_item_pull_export #(type REQ = uvm_sequence_item, type RSP = REQ) extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_sequencer #(type REQ = uvm_sequence_item, type RSP = REQ) extends uvm_sequencer_base;
        uvm_seq_item_pull_export #(REQ, RSP) seq_item_export;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
            seq_item_export = new("seq_item_export", this);
        endfunction
    endclass

    class uvm_seq_item_pull_port #(type REQ = uvm_sequence_item, type RSP = REQ) extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
        virtual function void connect(uvm_component provider);
        endfunction
        task get_next_item(output REQ t);
            t = null;
        endtask
        task try_next_item(output REQ t);
            t = null;
        endtask
        function void item_done(RSP item = null);
        endfunction
    endclass

    class uvm_analysis_port #(type T = uvm_object) extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
        virtual function void connect(uvm_component provider);
        endfunction
        virtual function void write(T t);
        endfunction
    endclass

    class uvm_analysis_imp #(type T = uvm_object, type IMP = uvm_component) extends uvm_component;
        IMP imp;
        function new(string name = "", IMP parent = null);
            super.new(name, parent);
            this.imp = parent;
        endfunction
    endclass

    class uvm_tlm_analysis_fifo #(type T = uvm_object) extends uvm_component;
        uvm_analysis_imp #(T, uvm_tlm_analysis_fifo #(T)) analysis_export;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
            analysis_export = new("analysis_export", this);
        endfunction
        task get(output T t);
            t = null;
        endtask
        function bit try_get(output T t);
            t = null;
            return 1'b0;
        endfunction
        function void write(T t);
        endfunction
    endclass

    class uvm_subscriber #(type T = uvm_object) extends uvm_component;
        uvm_analysis_imp #(T, uvm_subscriber #(T)) analysis_export;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
            analysis_export = new("analysis_export", this);
        endfunction
        virtual function void write(T t);
        endfunction
    endclass

    class uvm_driver #(type REQ = uvm_sequence_item, type RSP = REQ) extends uvm_component;
        uvm_seq_item_pull_port #(REQ, RSP) seq_item_port;
        REQ req;
        RSP rsp;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
            seq_item_port = new("seq_item_port", this);
        endfunction
    endclass

    class uvm_monitor extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_agent extends uvm_component;
        uvm_active_passive_enum is_active = UVM_ACTIVE;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_scoreboard extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_env extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_test extends uvm_component;
        function new(string name = "", uvm_component parent = null);
            super.new(name, parent);
        endfunction
    endclass

    class uvm_config_db #(type T = int);
        static function void set(uvm_component cntxt, string inst_name, string field_name, T value);
        endfunction
        static function bit get(uvm_component cntxt, string inst_name, string field_name, inout T value);
            return 1'b1;
        endfunction
    endclass

    class uvm_resource_db #(type T = int);
        static function void set(string scope, string name, T val, input uvm_object accessor = null);
        endfunction
        static function bit read_by_name(string scope, string name, inout T val, input uvm_object accessor = null);
            return 1'b1;
        endfunction
        static function bit read_by_type(string scope, inout T val, input uvm_object accessor = null);
            return 1'b1;
        endfunction
    endclass

    class uvm_root extends uvm_component;
        static uvm_root m_inst;
        function new(string name = "uvm_top", uvm_component parent = null);
            super.new(name, parent);
        endfunction
        static function uvm_root get();
            if (m_inst == null) m_inst = new("uvm_top");
            return m_inst;
        endfunction
        virtual function void print_topology();
        endfunction
    endclass

    uvm_root uvm_top = uvm_root::get();

    function void uvm_report_info(string id, string message, int verbosity = UVM_MEDIUM, string filename = "", int line = 0);
        $display("[%0t] [UVM_INFO] %s: %s", $time, id, message);
    endfunction
    function void uvm_report_warning(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
        $display("[%0t] [UVM_WARNING] %s: %s", $time, id, message);
    endfunction
    function void uvm_report_error(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
        $error("[%0t] [UVM_ERROR] %s: %s", $time, id, message);
    endfunction
    function void uvm_report_fatal(string id, string message, int verbosity = UVM_NONE, string filename = "", int line = 0);
        $fatal(1, "[%0t] [UVM_FATAL] %s: %s", $time, id, message);
    endfunction

    class uvm_report_server extends uvm_object;
        static uvm_report_server m_server;
        function new(string name = "uvm_report_server");
            super.new(name);
        endfunction
        static function uvm_report_server get_server();
            if (m_server == null) m_server = new("uvm_report_server");
            return m_server;
        endfunction
        virtual function int get_severity_count(int severity);
            return 0;
        endfunction
    endclass

    function void run_test(string test_name = "");
    endfunction

endpackage
`endif
