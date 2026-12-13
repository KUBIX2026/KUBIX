`timescale 1ns/1ps
// =============================================================================
// sn74hcs138_modelo.v  ·  SOLO SIMULACIÓN (no sintetizable)
// Modelo del decodificador 3 a 8 SN74HCS138 para los testbenches.
// Conexión en la placa: A0 <- sel_o[0], A1 <- sel_o[1], A2 = 0,
// G2A# <- ce_n_o, G2B# = 0, G1 = 1; Y0..Y3 -> CE# de las memorias 0..3.
// Avisa si cambian A2..A0 con el decodificador habilitado, porque eso puede
// producir un pulso espurio en el CE# de otra memoria.
// =============================================================================
module sn74hcs138_modelo #(
    parameter TPD = 20                  // ns, retardo de propagación (máx. 53 ns)
) (
    input  wire       a0, a1, a2,
    input  wire       g1, g2a_n, g2b_n,
    output wire [7:0] y_n
);
    wire       hab = g1 & ~g2a_n & ~g2b_n;
    wire [2:0] a   = {a2, a1, a0};
    integer    errores;

    initial errores = 0;

    assign #(TPD) y_n = hab ? ~(8'b0000_0001 << a) : 8'hFF;

    always @(a) begin
        if (hab === 1'b1 && $realtime > 0) begin
            errores = errores + 1;
            $display("ERROR [138] t=%0t ns: A2..A0 cambiaron con el decodificador habilitado", $realtime);
        end
    end
endmodule
