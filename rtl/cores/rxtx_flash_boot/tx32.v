// TX_32: registro de desplazamiento de 32 bits que envia (como tu 74165).
// Carga SINCRONA: en el flanco, si ld=1, toma 'din'.
// Desplaza a la izquierda en el flanco si en=1.
// La salida 'mosi' es REGISTRADA: sale del bit mas alto del registro.
// Envia MSB primero (el bit 31 sale primero).
//
// Imita tu 165: la carga ocurre en el flanco (no combinacional), y
// despues de cargar, mosi ya muestra el bit 31.

module tx32 (
    input  wire        clk,   // reloj puro
    input  wire        ld,    // carga sincrona (1 = carga din en el flanco)
    input  wire        en,    // habilita el desplazamiento
    input  wire [31:0] din,   // los 32 bits a enviar
    output wire        mosi   // sale el bit mas alto (registrado)
);

    reg [31:0] shift;

    assign mosi = shift[31];   // MSB, sale del registro

    always @(posedge clk) begin
        if (ld)
            shift <= din;                  // carga sincrona
        else if (en)
            shift <= {shift[30:0], 1'b1};  // desplaza a la izquierda
    end

endmodule
