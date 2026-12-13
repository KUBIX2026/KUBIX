`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// serial.v
// Bloque B4 (SERIAL) · Diagrama de estados E4_SERIAL · Funcional 4_SERIAL
// Subrutina SERIAL(dir, dato, ciclos) de P1 con handshake: start (llamada) /
// DONE (retorno). Por cada ciclo de SCLK desplaza 1 bit (SPI, qpi = 0) o
// 4 bits (QPI, qpi = 1). Cada medio periodo de SCLK lo autoriza el pulso
// sclk_tick de RELOJ: las órdenes marcadas con * en E4 solo se ejecutan cuando
// sclk_tick = 1.
//
// Los parámetros de la llamada (ciclos y la selección del argumento dato) se
// guardan en S_IDLE con ciclos_ld, en el mismo flanco en que llega start,
// porque quien llama solo los mantiene durante su estado de llamada.
// =============================================================================
module serial (
    input  wire        clk,
    input  wire        reset,
    // llamada SERIAL(dir, dato, ciclos)
    input  wire        start,           // pulso de llamada
    input  wire [1:0]  dir,             // 00 TX · 01 RX · 10 DUMMY
    input  wire [2:0]  d_sel,           // 000 CERO · 001 CMD · 010 OP · 011 A · 100 PTX
    input  wire [3:0]  ciclos,          // ciclos de SCLK de la llamada
    output wire        DONE,            // pulso de retorno
    // entradas de MUX dato (posibles valores del argumento dato)
    input  wire [31:0] dato_cmd,        // {CMD[k], 24'b0}  (INICIALIZACIÓN)
    input  wire [31:0] dato_op,         // {OP, 24'b0}      (ACCESO)
    input  wire [31:0] dato_a,          // {A, 8'b0}        (DIRECCIONAMIENTO)
    input  wire [31:0] dato_ptx,        // palabra_tx       (ESCRITURA)
    input  wire        qpi,             // registro qpi: 0 = SPI, 1 = QPI
    // RELOJ (P2)
    output wire        en,
    input  wire        sclk_tick,
    // valor devuelto por SERIAL (rx)
    output reg  [31:0] sr,
    // pines de las memorias
    output reg         sclk_o,          // SCLK, pin 6
    inout  wire [3:0]  sio_io           // SIO3..SIO0, pines 7, 3, 2, 5
);
    localparam TX     = 2'b00;
    localparam D_CMD  = 3'b001,
               D_OP   = 3'b010,
               D_A    = 3'b011,
               D_PTX  = 3'b100;

    // ------------------------------------------------------------------ datapath
    reg  [3:0]  ciclos_r;               // registro ciclos
    reg  [2:0]  d_sel_r;                // registro de la selección de dato
    reg  [31:0] dato;                   // MUX dato
    reg  [3:0]  cnt;                    // contador cnt
    reg  [3:0]  sio_out;                // registro sio_out
    reg  [3:0]  oe;                     // registro oe
    wire [3:0]  sio_in;
    wire        z_last;                 // comparador cnt == ciclos ? (anticipado)

    wire ciclos_ld, cnt_clr, sr_ld, oe_tx, oe_off;
    wire sclk_lo, sio_ld, sclk_hi, sr_sh, cnt_inc;   // órdenes con *

    always @(*) begin
        case (d_sel_r)
            D_CMD:   dato = dato_cmd;
            D_OP:    dato = dato_op;
            D_A:     dato = dato_a;
            D_PTX:   dato = dato_ptx;
            default: dato = 32'd0;      // CERO: 32'b0
        endcase
    end

    // z_last vale 1 en el último ciclo de SCLK: compara antes de incrementar
    assign z_last = ((cnt + 4'd1) == ciclos_r);

    always @(posedge clk) begin         // recepción de los parámetros
        if (reset) begin
            ciclos_r <= 4'd0;
            d_sel_r  <= 3'd0;
        end else if (ciclos_ld) begin
            ciclos_r <= ciclos;
            d_sel_r  <= d_sel;
        end
    end

    always @(posedge clk) begin
        if (reset)        cnt <= 4'd0;
        else if (cnt_clr) cnt <= 4'd0;               // cnt = 0
        else if (cnt_inc) cnt <= cnt + 4'd1;         // cnt ++
    end

    always @(posedge clk) begin
        if (reset)
            sr <= 32'd0;
        else if (sr_ld)
            sr <= dato;                              // sr = dato
        else if (sr_sh)
            sr <= qpi ? {sr[27:0], sio_in[3:0]}      // QPI: entra sio_in[3:0]
                      : {sr[30:0], sio_in[1]};       // SPI: entra SO (SIO1)
    end

    always @(posedge clk) begin
        if (reset)
            sio_out <= 4'b0000;
        else if (sio_ld)
            sio_out <= qpi ? sr[31:28]               // MUX sio_out
                           : {3'b000, sr[31]};
    end

    always @(posedge clk) begin
        if (reset)       oe <= 4'b1111;
        else if (oe_tx)  oe <= qpi ? 4'b1111 : 4'b0001;  // MUX oe
        else if (oe_off) oe <= 4'b0000;                  // bus libre
    end

    always @(posedge clk) begin
        if (reset)        sclk_o <= 1'b0;
        else if (sclk_hi) sclk_o <= 1'b1;
        else if (sclk_lo) sclk_o <= 1'b0;
    end

    // TRI x4: oe habilita sio_out en cada pin; sio_in lee el pin
    assign sio_io[0] = oe[0] ? sio_out[0] : 1'bz;
    assign sio_io[1] = oe[1] ? sio_out[1] : 1'bz;
    assign sio_io[2] = oe[2] ? sio_out[2] : 1'bz;
    assign sio_io[3] = oe[3] ? sio_out[3] : 1'bz;
    assign sio_in    = sio_io;

    // ------------------------------------------------------ CTRL_SERIAL (E4)
    localparam S_IDLE  = 3'd0,
               S_LD_TX = 3'd1,
               S_LD_RX = 3'd2,
               S_LO    = 3'd3,
               S_HI    = 3'd4,
               S_FIN   = 3'd5,
               S_END   = 3'd6;
    reg [2:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= S_IDLE;
        else case (estado)
            S_IDLE : if (start)     estado <= (dir == TX) ? S_LD_TX : S_LD_RX;  // rombo dir == TX ?
            S_LD_TX:                estado <= S_LO;
            S_LD_RX:                estado <= S_LO;
            S_LO   : if (sclk_tick) estado <= S_HI;
            S_HI   : if (sclk_tick) estado <= z_last ? S_FIN : S_LO;           // rombo cnt == ciclos ?
            S_FIN  : if (sclk_tick) estado <= S_END;
            S_END  :                estado <= S_IDLE;                           // FIN: devuelve sr
            default:                estado <= S_IDLE;
        endcase
    end

    // Salidas de Moore
    assign ciclos_ld = (estado == S_IDLE);
    assign cnt_clr   = (estado == S_LD_TX) | (estado == S_LD_RX);
    assign sr_ld     = (estado == S_LD_TX);
    assign oe_tx     = (estado == S_LD_TX);
    assign oe_off    = (estado == S_LD_RX) | (estado == S_END);
    assign en        = (estado == S_LD_TX) | (estado == S_LD_RX) | (estado == S_LO) |
                       (estado == S_HI)    | (estado == S_FIN);
    assign DONE      = (estado == S_END);
    // Salidas con * (AND con sclk_tick)
    assign sclk_lo   = ((estado == S_LO) | (estado == S_FIN)) & sclk_tick;
    assign sio_ld    = (estado == S_LO) & sclk_tick;
    assign sclk_hi   = (estado == S_HI) & sclk_tick;
    assign sr_sh     = (estado == S_HI) & sclk_tick;
    assign cnt_inc   = (estado == S_HI) & sclk_tick;

endmodule
`default_nettype wire
