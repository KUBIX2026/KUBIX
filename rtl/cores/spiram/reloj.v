`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// reloj.v
// Bloque B1 (RELOJ) · Diagrama de estados E1_RELOJ · Funcional 1_RELOJ
// Proceso concurrente P2: mientras SERIAL mantiene en = 1, genera el pulso
// sclk_tick que autoriza cada medio periodo de SCLK (cada DIV_H ciclos de clk).
// =============================================================================
module reloj #(
    parameter DIV_H = 1                 // ciclos de clk por medio periodo de SCLK
) (
    input  wire clk,
    input  wire reset,
    input  wire en,                     // <- SERIAL
    output wire sclk_tick               // -> SERIAL
);
    // ------------------------------------------------------------------ datapath
    reg  [3:0] div_cnt;                 // contador div_cnt (4 bits)
    wire       tc;                      // comparador div_cnt == DIV_H - 1 ?
    wire       div_clr, div_en, tick_en;

    assign tc = (div_cnt == DIV_H - 1);

    always @(posedge clk) begin
        if (reset)
            div_cnt <= 4'd0;            // valores de reset: div_cnt = 0
        else if (div_clr | tc)          // OR -> CLR
            div_cnt <= 4'd0;
        else if (div_en)                // caja div_cnt ++
            div_cnt <= div_cnt + 4'd1;
    end

    assign sclk_tick = tick_en & tc;    // AND: caja sclk_tick = 1

    // ------------------------------------------------------- CTRL_RELOJ (E1)
    localparam R_STOP = 1'b0,
               R_RUN  = 1'b1;
    reg estado;

    always @(posedge clk) begin
        if (reset)
            estado <= R_STOP;           // estado de reset
        else case (estado)
            R_STOP: if (en)  estado <= R_RUN;   // rombo en == 1 ?
            R_RUN : if (!en) estado <= R_STOP;
            default:         estado <= R_STOP;
        endcase
    end

    // Salidas de Moore
    assign div_clr = (estado == R_STOP);
    assign div_en  = (estado == R_RUN);
    assign tick_en = (estado == R_RUN);

endmodule
`default_nettype wire
