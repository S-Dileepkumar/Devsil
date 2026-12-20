module srlatch (
    input  wire s,
    input  wire r,
    output wire q,
    output wire qb
);
    wire n1, n2;
    nand (n1, q, r);
    nand (n2, qb, s);
    nand (q, n1, qb);
    nand (qb, n2, q);
endmodule
