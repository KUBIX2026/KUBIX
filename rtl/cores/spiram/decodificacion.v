`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// decodificacion.v
// Bloque B8 (DECODIFICACIÓN) · sin diagrama de estados (combinacional)
// Funcional 7_DECODIFICACION: sel = addr_r[24:23] (cada memoria tiene 8 MB).
// =============================================================================
module decodificacion (
    input  wire [24:0] addr_r,
    output wire [1:0]  sel              // -> registro sel_o (entrada D_SEL)
);
    assign sel = addr_r[24:23];         // cables addr_r[24] -> sel[1], addr_r[23] -> sel[0]
endmodule
`default_nettype wire
