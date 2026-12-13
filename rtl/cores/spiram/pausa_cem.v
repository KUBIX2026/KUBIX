`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// pausa_cem.v
// Bloque B5 (PAUSA_CEM) · Diagrama de estados E5_PAUSA_CEM
// Funcional 11_PAUSA_CEM (con 12_ACTIVAR_CHIP y 13_LIBERAR_CHIP en línea)
// Si VIGILANTE_CEM avisó (t_cem = 1), libera la memoria para que refresque,
// la vuelve a activar y reenvía el encabezado (opcode, dirección y, en
// lectura, los ciclos de espera). No tiene datapath propio.
// =============================================================================
module pausa_cem #(
    parameter N_DUMMY = 6               // ciclos de espera de la lectura 0xEB
) (
    input  wire       clk,
    input  wire       reset,
    input  wire       go_pau,           // <- ESCRITURA, LECTURA
    output wire       done_pau,
    input  wire       t_cem,            // <- VIGILANTE_CEM
    input  wire       we_r,             // <- ACCESO
    // registro ce_n_o (LIBERAR_CHIP / ACTIVAR_CHIP en línea)
    output wire       ce_off,
    output wire       ce_on,
    // ESPERA
    output wire       t_go,
    output reg  [1:0] t_sel,
    input  wire       T_DONE,
    // SERIAL
    output wire       start,
    output reg  [1:0] dir,
    output reg  [2:0] d_sel,
    output reg  [3:0] ciclos,
    input  wire       DONE,
    // DIRECCIONAMIENTO
    output wire       go_dir,
    input  wire       done_dir
);
    localparam [3:0] NDUM = N_DUMMY;
    localparam SEL_DEC = 2'b01, SEL_CPH = 2'b11;
    localparam TX = 2'b00, DUMMY = 2'b10;
    localparam D_CERO = 3'b000, D_OP = 3'b010;

    localparam P_IDLE  = 4'd0,  P_CEOFF = 4'd1,  P_CPH_W = 4'd2,  P_CEON  = 4'd3,
               P_DEC_W = 4'd4,  P_OP    = 4'd5,  P_OP_W  = 4'd6,  P_DIR   = 4'd7,
               P_DIR_W = 4'd8,  P_DUM   = 4'd9,  P_DUM_W = 4'd10, P_FIN   = 4'd11;
    reg [3:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= P_IDLE;
        else case (estado)
            P_IDLE : if (go_pau)                       // rombo t_cem == 1 ?
                         estado <= t_cem ? P_CEOFF : P_FIN;
            P_CEOFF:                 estado <= P_CPH_W;  // LIBERAR_CHIP(T_CPH)
            P_CPH_W: if (T_DONE)     estado <= P_CEON;
            P_CEON :                 estado <= P_DEC_W;  // ACTIVAR_CHIP()
            P_DEC_W: if (T_DONE)     estado <= P_OP;
            P_OP   :                 estado <= P_OP_W;   // SERIAL(TX, {OP, 24'b0}, 2)
            P_OP_W : if (DONE)       estado <= P_DIR;
            P_DIR  :                 estado <= P_DIR_W;  // DIRECCIONAMIENTO(addr_r)
            P_DIR_W: if (done_dir)   estado <= we_r ? P_FIN : P_DUM;   // rombo we_r == 0 ?
            P_DUM  :                 estado <= P_DUM_W;  // SERIAL(DUMMY, 32'b0, N_DUMMY)
            P_DUM_W: if (DONE)       estado <= P_FIN;
            P_FIN  :                 estado <= P_IDLE;   // FIN: retorna
            default:                 estado <= P_IDLE;
        endcase
    end

    // Salidas de Moore
    assign ce_off   = (estado == P_CEOFF);
    assign ce_on    = (estado == P_CEON);
    assign t_go     = (estado == P_CEOFF) | (estado == P_CEON);
    assign start    = (estado == P_OP) | (estado == P_DUM);
    assign go_dir   = (estado == P_DIR);
    assign done_pau = (estado == P_FIN);

    always @(*) begin
        t_sel  = 2'b00;  dir = TX;  d_sel = D_CERO;  ciclos = 4'd0;
        case (estado)
            P_CEOFF: t_sel = SEL_CPH;
            P_CEON : t_sel = SEL_DEC;
            P_OP   : begin dir = TX;    d_sel = D_OP;   ciclos = 4'd2;    end
            P_DUM  : begin dir = DUMMY; d_sel = D_CERO; ciclos = NDUM;    end
            default: ;
        endcase
    end

endmodule
`default_nettype wire
