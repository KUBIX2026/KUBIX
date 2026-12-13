`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// direccionamiento.v
// Bloque B9 (DIRECCIONAMIENTO) · Diagrama de estados E8_DIRECCIONAMIENTO
// Funcional 8_DIRECCIONAMIENTO: envía en QPI la dirección de 24 bits dentro de
// la memoria, alineada a palabra: SERIAL(TX, {A, 8'b0}, 6).
// =============================================================================
module direccionamiento (
    input  wire        clk,
    input  wire        reset,
    input  wire        go_dir,          // <- ACCESO, PAUSA_CEM
    output wire        done_dir,
    input  wire [24:0] addr_r,          // <- ACCESO
    output wire [31:0] dato_a,          // {A, 8'b0} -> MUX dato de SERIAL
    // SERIAL
    output wire        start,
    output reg  [1:0]  dir,
    output reg  [2:0]  d_sel,
    output reg  [3:0]  ciclos,
    input  wire        DONE
);
    localparam TX = 2'b00;
    localparam D_CERO = 3'b000, D_A = 3'b011;

    // ------------------------------------------------------------------ datapath
    wire [23:0] A;
    assign A      = {1'b0, addr_r[22:2], 2'b00};   // caja A = {1'b0, addr_r[22:2], 2'b00}
    assign dato_a = {A, 8'd0};

    // ----------------------------------------------------------- CTRL_DIR (E8)
    localparam D_IDLE = 2'd0, D_TX = 2'd1, D_TX_W = 2'd2, D_FIN = 2'd3;
    reg [1:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= D_IDLE;
        else case (estado)
            D_IDLE: if (go_dir) estado <= D_TX;     // inicio DIRECCIONAMIENTO(addr_r)
            D_TX  :             estado <= D_TX_W;   // SERIAL(TX, {A, 8'b0}, 6)
            D_TX_W: if (DONE)   estado <= D_FIN;
            D_FIN :             estado <= D_IDLE;   // FIN: retorna
            default:            estado <= D_IDLE;
        endcase
    end

    // Salidas de Moore
    assign start    = (estado == D_TX);
    assign done_dir = (estado == D_FIN);

    always @(*) begin
        dir = TX;  d_sel = D_CERO;  ciclos = 4'd0;
        if (estado == D_TX) begin
            dir = TX;  d_sel = D_A;  ciclos = 4'd6;
        end
    end

endmodule
`default_nettype wire
