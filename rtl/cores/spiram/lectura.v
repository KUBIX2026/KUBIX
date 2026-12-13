`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// lectura.v
// Bloque B11 (LECTURA) · Diagrama de estados E10_LECTURA
// Funcional 10_LECTURA: ciclos de espera, PAUSA_CEM y recepción de la palabra
// en QPI: rx = SERIAL(RX, 32'b0, 8); palabra = swap(rx). rx es el registro sr.
// =============================================================================
module lectura #(
    parameter N_DUMMY = 6               // ciclos de espera de la lectura 0xEB
) (
    input  wire        clk,
    input  wire        reset,
    input  wire        go_lec,          // <- ACCESO
    output wire        done_lec,
    input  wire [31:0] sr,              // rx: valor devuelto por SERIAL
    output reg  [31:0] palabra,         // -> ACCESO (rdata = palabra)
    // PAUSA_CEM
    output wire        go_pau,
    input  wire        done_pau,
    // SERIAL
    output wire        start,
    output reg  [1:0]  dir,
    output reg  [2:0]  d_sel,
    output reg  [3:0]  ciclos,
    input  wire        DONE
);
    localparam [3:0] NDUM = N_DUMMY;
    localparam RX = 2'b01, DUMMY = 2'b10;
    localparam D_CERO = 3'b000;

    // ------------------------------------------------------------------ datapath
    wire pal_ld;
    always @(posedge clk) begin         // palabra = {rx[7:0], rx[15:8], rx[23:16], rx[31:24]}
        if (reset)       palabra <= 32'd0;
        else if (pal_ld) palabra <= {sr[7:0], sr[15:8], sr[23:16], sr[31:24]};   // swap(sr)
    end

    // ---------------------------------------------------------- CTRL_LEC (E10)
    localparam L_IDLE = 3'd0, L_DUM = 3'd1, L_DUM_W = 3'd2, L_PAU = 3'd3,
               L_PAU_W = 3'd4, L_RX = 3'd5, L_RX_W = 3'd6, L_FIN = 3'd7;
    reg [2:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= L_IDLE;
        else case (estado)
            L_IDLE : if (go_lec)   estado <= L_DUM;    // inicio LECTURA(...)
            L_DUM  :               estado <= L_DUM_W;  // SERIAL(DUMMY, 32'b0, N_DUMMY)
            L_DUM_W: if (DONE)     estado <= L_PAU;
            L_PAU  :               estado <= L_PAU_W;  // PAUSA_CEM(...)
            L_PAU_W: if (done_pau) estado <= L_RX;
            L_RX   :               estado <= L_RX_W;   // rx = SERIAL(RX, 32'b0, 8)
            L_RX_W : if (DONE)     estado <= L_FIN;
            L_FIN  :               estado <= L_IDLE;   // FIN: devuelve palabra
            default:               estado <= L_IDLE;
        endcase
    end

    // Salidas de Moore
    assign start    = (estado == L_DUM) | (estado == L_RX);
    assign go_pau   = (estado == L_PAU);
    assign pal_ld   = (estado == L_FIN);
    assign done_lec = (estado == L_FIN);

    always @(*) begin
        dir = 2'b00;  d_sel = D_CERO;  ciclos = 4'd0;
        case (estado)
            L_DUM: begin dir = DUMMY; d_sel = D_CERO; ciclos = NDUM; end
            L_RX : begin dir = RX;    d_sel = D_CERO; ciclos = 4'd8; end
            default: ;
        endcase
    end

endmodule
`default_nettype wire
