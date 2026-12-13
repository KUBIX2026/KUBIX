`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// escritura.v
// Bloque B10 (ESCRITURA) · Diagrama de estados E9_ESCRITURA
// Funcional 9_ESCRITURA: llama a PAUSA_CEM y envía la palabra en QPI con los
// bytes reordenados (la CPU es little-endian y la memoria guarda primero el
// byte de la dirección más baja): SERIAL(TX, palabra_tx, 8).
// =============================================================================
module escritura (
    input  wire        clk,
    input  wire        reset,
    input  wire        go_esc,          // <- ACCESO
    output wire        done_esc,
    input  wire [31:0] wdata_r,         // <- ACCESO
    output wire [31:0] dato_ptx,        // palabra_tx -> MUX dato de SERIAL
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
    localparam TX = 2'b00;
    localparam D_CERO = 3'b000, D_PTX = 3'b100;

    // ------------------------------------------------------------------ datapath
    // caja palabra_tx = {wdata_r[7:0], wdata_r[15:8], wdata_r[23:16], wdata_r[31:24]}
    assign dato_ptx = {wdata_r[7:0], wdata_r[15:8], wdata_r[23:16], wdata_r[31:24]};

    // ----------------------------------------------------------- CTRL_ESC (E9)
    localparam W_IDLE = 3'd0, W_PAU = 3'd1, W_PAU_W = 3'd2,
               W_TX   = 3'd3, W_TX_W = 3'd4, W_FIN = 3'd5;
    reg [2:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= W_IDLE;
        else case (estado)
            W_IDLE : if (go_esc)   estado <= W_PAU;    // inicio ESCRITURA(...)
            W_PAU  :               estado <= W_PAU_W;  // PAUSA_CEM(...)
            W_PAU_W: if (done_pau) estado <= W_TX;
            W_TX   :               estado <= W_TX_W;   // SERIAL(TX, palabra_tx, 8)
            W_TX_W : if (DONE)     estado <= W_FIN;
            W_FIN  :               estado <= W_IDLE;   // FIN: retorna
            default:               estado <= W_IDLE;
        endcase
    end

    // Salidas de Moore
    assign go_pau   = (estado == W_PAU);
    assign start    = (estado == W_TX);
    assign done_esc = (estado == W_FIN);

    always @(*) begin
        dir = TX;  d_sel = D_CERO;  ciclos = 4'd0;
        if (estado == W_TX) begin
            dir = TX;  d_sel = D_PTX;  ciclos = 4'd8;
        end
    end

endmodule
`default_nettype wire
