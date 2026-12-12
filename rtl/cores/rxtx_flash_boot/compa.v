// Comparador. Compara la cuenta 'a' con un valor fijo 'b' = 32.
// Da tres salidas: a<b, a=b, a>b.
// Sirve para el envio y para la recepcion (los dos comparan con 32).

module compa (
    input  wire [5:0] a,     // la cuenta del contador
    output wire       a_lt_b, // a < b
    output wire       a_eq_b, // a = b  (llegamos a 32)
    output wire       a_gt_b  // a > b
);

    localparam [5:0] B = 6'd32;   // el tope fijo

    assign a_lt_b = (a <  B);
    assign a_eq_b = (a == B);
    assign a_gt_b = (a >  B);

endmodule
