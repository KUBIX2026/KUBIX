// Contador de recepcion. Cuenta de 0 a 32.
// Igual que cont_env: sube 1 por flanco si 'en' = 1, 'clr' lo limpia.

module cont_rec (
    input  wire       clk,   // reloj puro
    input  wire       en,    // habilita el conteo
    input  wire       clr,   // pone la cuenta en 0
    output reg [5:0]  q      // la cuenta (0 a 32)
);

    always @(posedge clk) begin
        if (clr)
            q <= 6'd0;
        else if (en)
            q <= q + 6'd1;
    end

endmodule
