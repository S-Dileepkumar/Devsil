// Clean-room, source-level AXI3/UVM-style VIP package for the sanity example.
// The package is intentionally self-contained and Apache-2.0 compatible.
// Covergroups are inputs for testing DevSil's native support; the current
// runtime does not yet sample them.

package axi3_vip_pkg;
    import uvm_pkg::*;

    typedef enum logic [1:0] {
        AXI3_OKAY   = 2'b00,
        AXI3_EXOKAY = 2'b01,
        AXI3_SLVERR = 2'b10,
        AXI3_DECERR = 2'b11
    } axi3_resp_e;

    typedef enum logic [1:0] {
        AXI3_FIXED = 2'b00,
        AXI3_INCR  = 2'b01,
        AXI3_WRAP  = 2'b10
    } axi3_burst_e;

    class axi3_transaction extends uvm_sequence_item;
        rand logic [11:0] awid;
        rand logic [31:0] awaddr;
        rand logic [3:0]  awlen;
        rand logic [2:0]  awsize;
        rand logic [1:0]  awburst;
        rand logic [31:0] wdata;
        rand logic [3:0]  wstrb;

        constraint burst_length_c {
            awlen inside {[0:15]};
            awsize inside {0, 1, 2};
            awburst inside {0, 1, 2};
            awaddr[31:16] == 16'h0000;
        }
    endclass

    class axi3_monitor extends uvm_component;
        function void report_phase(uvm_phase phase);
            // The native runtime discovers this component; protocol observations
            // in the dedicated scoreboard are exported through VCD.
        endfunction
    endclass

    class axi3_scoreboard extends uvm_component;
        function void report_phase(uvm_phase phase);
            // The scoreboard maps expected writes to observed read responses.
        endfunction
    endclass

    class axi3_sanity_test extends uvm_test;
        axi3_monitor monitor;
        axi3_scoreboard scoreboard;
    endclass

    covergroup axi3_transaction_cg(
        input logic [1:0] awburst_arg,
        input logic [3:0] awlen_arg,
        input logic [2:0] awsize_arg,
        input logic [3:0] wstrb_arg
    );
        cp_burst_type:
            coverpoint awburst_arg {
                bins fixed = {0};
                bins incr  = {1};
                bins wrap  = {2};
                illegal_bins reserved = {3};
            }
        cp_length:
            coverpoint awlen_arg {
                bins single = {0};
                bins short  = {[1:3]};
                bins medium_len = {[4:7]};
                bins long   = {[8:15]};
            }
        cp_size:
            coverpoint awsize_arg {
                bins byte_size = {0};
                bins halfword  = {1};
                bins word      = {2};
                bins invalid   = {[3:7]};
            }
        cp_strobe:
            coverpoint wstrb_arg {
                bins byte_lane_0 = {4'h1};
                bins byte_lane_1 = {4'h2};
                bins byte_lane_2 = {4'h4};
                bins byte_lane_3 = {4'h8};
                bins lower_half  = {4'h3};
                bins upper_half  = {4'hc};
                bins partial     = {4'h5, 4'ha};
                bins all_bytes   = {4'hf};
            }
        cross_length_burst:
            cross cp_length, cp_burst_type;
    endgroup

endpackage
