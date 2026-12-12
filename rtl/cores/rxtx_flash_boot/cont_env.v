// Contador de envio. Cuenta de 0 a 32.
// Sube 1 cada flanco de subida, solo si 'en' = 1.
// 'clr' lo vuelve a 0.

module cont_env (
    input  wire       clk,   // reloj puro
    input  wire       en,    // habilita el conteo
    input  wire       clr,   // pone la cuenta en 0
    output reg [5:0]  q      // la cuenta (0 a 32, caben en 6 bits)
);

    always @(posedge clk) begin
        if (clr)
            q <= 6'd0;
        else if (en)
            q <= q + 6'd1;
    end

endmodule
