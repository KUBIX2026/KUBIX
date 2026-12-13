`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// inicializacion.v
// Bloque B6 (INICIALIZACIÓN) · Diagrama de estados E6_INICIALIZACION
// Funcional 5_INICIALIZACION (con 12_ACTIVAR_CHIP y 13_LIBERAR_CHIP en línea)
// Etapa 1 de P1: tras el reset espera T_PWR y envía en SPI, a cada una de las
// cuatro memorias, los comandos 0x66 (reset enable), 0x99 (reset) y 0x35
// (entrar a QPI). Al terminar deja qpi = 1 y mantiene init_done = 1.
// Los registros compartidos sel_o, ce_n_o y qpi están en spiram_ctrl.
// =============================================================================
module inicializacion (
    input  wire        clk,
    input  wire        reset,
    output wire        busy_i,          // -> lógica wbusy / rbusy
    output wire        init_done,       // -> ACCESO
    // registros compartidos
    output wire        ce_on,
    output wire        ce_off,
    output wire        sel_ld_chip,
    output wire        sel_clr,
    output wire [1:0]  chip,            // valor para sel_o = chip
    output wire        qpi_set,
    // ESPERA
    output wire        t_go,
    output reg  [1:0]  t_sel,
    input  wire        T_DONE,
    // SERIAL
    output wire        start,
    output reg  [1:0]  dir,
    output reg  [2:0]  d_sel,
    output reg  [3:0]  ciclos,
    output wire [31:0] dato_cmd,        // {CMD[k], 24'b0}
    input  wire        DONE
);
    localparam SEL_PWR = 2'b00, SEL_DEC = 2'b01, SEL_GAP = 2'b10;
    localparam TX = 2'b00;
    localparam D_CERO = 3'b000, D_CMD = 3'b001;

    // ------------------------------------------------------------------ datapath
    reg  [1:0] k;                       // contador k (comando)
    reg  [1:0] chip_r;                  // contador chip
    reg  [7:0] cmd;                     // ROM CMD
    wire       z_k, z_chip;
    wire       k_clr, k_inc, chip_clr, chip_inc;

    assign z_k    = (k == 2'd2);        // comparador k == 2 ?
    assign z_chip = (chip_r == 2'd3);   // comparador chip == 3 ?

    always @(*) begin                   // CMD = {0x66, 0x99, 0x35}
        case (k)
            2'd0:    cmd = 8'h66;       // reset enable
            2'd1:    cmd = 8'h99;       // reset
            default: cmd = 8'h35;       // entrar a QPI
        endcase
    end

    assign dato_cmd = {cmd, 24'd0};     // cables {CMD[k], 24'b0}
    assign chip     = chip_r;

    always @(posedge clk) begin
        if (reset)          k <= 2'd0;
        else if (k_clr)     k <= 2'd0;               // k = 0
        else if (k_inc)     k <= k + 2'd1;           // k ++
    end

    always @(posedge clk) begin
        if (reset)          chip_r <= 2'd0;
        else if (chip_clr)  chip_r <= 2'd0;          // chip = 0
        else if (chip_inc)  chip_r <= chip_r + 2'd1; // chip ++
    end

    // ---------------------------------------------------------- CTRL_INIT (E6)
    localparam I_RESET = 4'd0,  I_PWR   = 4'd1,  I_PWR_W = 4'd2,  I_SEL   = 4'd3,
               I_CE    = 4'd4,  I_CE_W  = 4'd5,  I_TX    = 4'd6,  I_TX_W  = 4'd7,
               I_CEOFF = 4'd8,  I_GAP_W = 4'd9,  I_KINC  = 4'd10, I_CHIP  = 4'd11,
               I_END   = 4'd12, I_DONE  = 4'd13;
    reg [3:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= I_RESET;          // rombo ¿reset liberado? (NO)
        else case (estado)
            I_RESET:               estado <= I_PWR;     // reset liberado
            I_PWR  :               estado <= I_PWR_W;   // ESPERA(T_PWR)
            I_PWR_W: if (T_DONE)   estado <= I_SEL;
            I_SEL  :               estado <= I_CE;      // sel_o = chip
            I_CE   :               estado <= I_CE_W;    // ACTIVAR_CHIP()
            I_CE_W : if (T_DONE)   estado <= I_TX;
            I_TX   :               estado <= I_TX_W;    // SERIAL(TX, {CMD[k], 24'b0}, 8)
            I_TX_W : if (DONE)     estado <= I_CEOFF;
            I_CEOFF:               estado <= I_GAP_W;   // LIBERAR_CHIP(T_GAP)
            I_GAP_W: if (T_DONE) begin                   // rombos k == 2 ? y chip == 3 ?
                         if (!z_k)        estado <= I_KINC;
                         else if (!z_chip) estado <= I_CHIP;
                         else              estado <= I_END;
                     end
            I_KINC :               estado <= I_CE;      // k ++
            I_CHIP :               estado <= I_SEL;     // chip ++ ; k = 0
            I_END  :               estado <= I_DONE;    // qpi = 1 ; sel_o = 00
            I_DONE :               estado <= I_DONE;    // siempre (hasta el próximo reset)
            default:               estado <= I_RESET;
        endcase
    end

    // Salidas de Moore
    assign busy_i      = (estado != I_END) && (estado != I_DONE);
    assign ce_off      = (estado == I_RESET) | (estado == I_CEOFF);
    assign ce_on       = (estado == I_CE);
    assign sel_clr     = (estado == I_RESET) | (estado == I_END);
    assign sel_ld_chip = (estado == I_SEL);
    assign chip_clr    = (estado == I_RESET);
    assign chip_inc    = (estado == I_CHIP);
    assign k_clr       = (estado == I_RESET) | (estado == I_CHIP);
    assign k_inc       = (estado == I_KINC);
    assign qpi_set     = (estado == I_END);
    assign init_done   = (estado == I_DONE);
    assign t_go        = (estado == I_PWR) | (estado == I_CE) | (estado == I_CEOFF);
    assign start       = (estado == I_TX);

    always @(*) begin
        t_sel = SEL_PWR;  dir = TX;  d_sel = D_CERO;  ciclos = 4'd0;
        case (estado)
            I_PWR  : t_sel = SEL_PWR;
            I_CE   : t_sel = SEL_DEC;
            I_CEOFF: t_sel = SEL_GAP;
            I_TX   : begin dir = TX; d_sel = D_CMD; ciclos = 4'd8; end
            default: ;
        endcase
    end

endmodule
`default_nettype wire
