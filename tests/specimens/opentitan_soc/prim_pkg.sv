// OpenTitan-style shared primitive package (packages, typedefs, enums, params)
package prim_pkg;
    parameter int DW = 32;
    typedef enum logic [1:0] {
        OpRead  = 2'b00,
        OpWrite = 2'b01,
        OpRmw   = 2'b10
    } tl_op_e;

    typedef struct packed {
        logic          valid;
        tl_op_e        op;
        logic [DW-1:0] addr;
        logic [DW-1:0] data;
    } tl_h2d_t;
endpackage
