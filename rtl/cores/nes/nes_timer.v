// ---------------------------------------------------------------------------
// nes_timer.v  -  Bloque "Timer" del diagrama
//
// Entradas : clk_in, rst_n, time_rst (limpia el temporizador)
// Salidas  : time_done_clk   -> pulso de 1 ciclo cada 6 us  (semiperiodo de clock)
//            time_done_latch -> pulso de 1 ciclo a los 12 us (ancho del latch)
//
// El contador cuenta mientras time_rst = 0 y se recarga solo cada 6 us, de modo
// que al pasar de CLK_HIGH a CLK_LOW (ambos con time_rst = 0) el conteo ya
// reinicia limpio. El flag "half" distingue el segundo tramo de 6 us (12 us).
// ---------------------------------------------------------------------------
module nes_timer #(
    parameter CLK_FREQ = 27_000_000,          // Hz (Tang Nano 9K: 27 MHz)
    parameter HALF_US  = 200                 // semiperiodo de clock en us; el latch dura el doble      
)(
    input  wire clk_in,
    input  wire rst_n,
    input  wire time_rst,
    output wire time_done_clk,
    output wire time_done_latch
);
    // Ciclos de reloj en 6 us (27 MHz -> 162)
    localparam integer CLK_CYC = (CLK_FREQ / 1000) * HALF_US / 1000;

    reg [15:0] count = 16'd0;
    reg        half  = 1'b0;

    wire tick = (count == CLK_CYC - 1);

    always @(posedge clk_in) begin
        if (!rst_n || time_rst) begin
            count <= 16'd0;
            half  <= 1'b0;
        end else if (tick) begin
            count <= 16'd0;
            half  <= ~half;
        end else begin
            count <= count + 16'd1;
        end
    end

    assign time_done_clk   = tick;           // HALF_US
    assign time_done_latch = tick & half;    // 2 HALF_US

endmodule
