`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// espera.v
// Bloque B2 (ESPERA) · Diagrama de estados E2_ESPERA · Funcional 2_ESPERA
// Subrutina ESPERA(T) de P1 con handshake: t_go (llamada) / T_DONE (retorno).
// T_DONE llega T + 1 ciclos después de t_go (T ciclos de cuenta + el estado
// final); como todas las T son tiempos mínimos del datasheet, el ciclo extra
// no afecta.
// =============================================================================
module espera #(
    parameter T_PWR = 4050,             // 150 us a 27 MHz (encendido)
    parameter T_DEC = 2,                // propagación del SN74HCS138
    parameter T_GAP = 2,                // CE# en alto entre comandos (tRST)
    parameter T_CPH = 2                 // CE# en alto entre transacciones
) (
    input  wire       clk,
    input  wire       reset,
    input  wire       t_go,             // pulso de llamada
    input  wire [1:0] t_sel,            // 00 PWR · 01 DEC · 10 GAP · 11 CPH
    output wire       T_DONE            // pulso de retorno
);
    // Constantes guardadas ya restadas (T - 1)
    localparam [11:0] TM1_PWR = T_PWR - 1,
                      TM1_DEC = T_DEC - 1,
                      TM1_GAP = T_GAP - 1,
                      TM1_CPH = T_CPH - 1;

    // ------------------------------------------------------------------ datapath
    reg  [11:0] mux_T;                  // MUX T (argumento T de ESPERA(T))
    reg  [11:0] T;                      // registro T
    reg  [11:0] cnt_t;                  // contador cnt_t
    wire        z_t;                    // comparador cnt_t == T - 1 ?
    wire        tlim_ld, t_clr, t_inc;

    always @(*) begin
        case (t_sel)
            2'b00:   mux_T = TM1_PWR;
            2'b01:   mux_T = TM1_DEC;
            2'b10:   mux_T = TM1_GAP;
            default: mux_T = TM1_CPH;
        endcase
    end

    assign z_t = (cnt_t == T);

    always @(posedge clk) begin
        if (reset)        T <= 12'd0;
        else if (tlim_ld) T <= mux_T;   // recepción del parámetro T
    end

    always @(posedge clk) begin
        if (reset)        cnt_t <= 12'd0;
        else if (t_clr)   cnt_t <= 12'd0;            // cnt_t = 0
        else if (t_inc)   cnt_t <= cnt_t + 12'd1;    // caja cnt_t ++
    end

    // ------------------------------------------------------- CTRL_ESPERA (E2)
    localparam E_IDLE = 2'd0,
               E_CNT  = 2'd1,
               E_FIN  = 2'd2;
    reg [1:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= E_IDLE;
        else case (estado)
            E_IDLE: if (t_go) estado <= E_CNT;   // inicio ESPERA(T)
            E_CNT : if (z_t)  estado <= E_FIN;   // rombo cnt_t == T - 1 ?
            E_FIN :           estado <= E_IDLE;  // FIN: retorna
            default:          estado <= E_IDLE;
        endcase
    end

    // Salidas de Moore
    assign tlim_ld = (estado == E_IDLE);
    assign t_clr   = (estado == E_IDLE);
    assign t_inc   = (estado == E_CNT);
    assign T_DONE  = (estado == E_FIN);

endmodule
`default_nettype wire
