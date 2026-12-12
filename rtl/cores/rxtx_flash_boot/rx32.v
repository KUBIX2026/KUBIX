// RX_32: registro de desplazamiento de 32 bits que recibe (74164 modificado).
// Tiene ENABLE: solo desplaza cuando 'en' = 1.
// Cuando 'en' = 0, se queda quieto (guarda el dato). Esto resuelve
// el problema de que el 164 original se comia el dato al seguir girando.
// 'mr' (reset) lo pone todo en 0.

module rx32 (
    input  wire        clk,   // reloj puro
    input  wire        en,    // habilita el desplazamiento (recibiendo)
    input  wire        mr,    // master reset (1 = limpia a 0)
    input  wire        miso,  // bit que llega de la Flash
    output reg  [31:0] q      // los 32 bits recibidos
);

    always @(posedge clk) begin
        if (mr)
            q <= 32'd0;
        else if (en)
            q <= {q[30:0], miso};   // corre a la izquierda y mete MISO
        // si en = 0: q no cambia (se queda quieto)
    end

endmodule
