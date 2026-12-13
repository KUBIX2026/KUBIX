`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// spiram_ctrl.v
// Bloque B0 (SPIRAM_CTRL, diagrama general) · Diagrama de estados E0_GENERAL
// Funcional 0_PROCESOS
// Controlador Quad-SPI para 4 memorias APS6404L-3SQR (8 MB cada una) con
// selección por SN74HCS138. Interfaz de la caja negra: una petición de lectura
// o escritura de una palabra de 32 bits (cs, rd, wr, addr, wdata) y las
// señales de ocupado wbusy / rbusy.
//
//   P1 (proceso principal): UNIDAD DE CONTROL (INICIALIZACIÓN, ACCESO,
//       DIRECCIONAMIENTO, ESCRITURA, LECTURA, PAUSA_CEM) + SERIAL + ESPERA
//   P2: RELOJ            P3: VIGILANTE_CEM
//
// Aquí están los registros compartidos (ce_n_o, sel_o, qpi) y las compuertas
// OR que combinan las llamadas de varias FSM a un mismo método: cada FSM pone
// sus salidas de llamada en 0 fuera de su estado de llamada, y nunca hay dos
// llamadas simultáneas al mismo método.
// =============================================================================
module spiram_ctrl #(
    parameter DIV_H     = 1,            // SCLK = clk / (2 * DIV_H) = 13,5 MHz
    parameter T_PWR     = 4050,         // 150 us a 27 MHz
    parameter T_DEC     = 2,
    parameter T_GAP     = 2,
    parameter T_CPH     = 2,
    parameter T_CEM_LIM = 88,
    parameter N_DUMMY   = 6
) (
    input  wire        clk,
    input  wire        reset,           // activo en alto
    // petición
    input  wire        cs,
    input  wire        rd,
    input  wire        wr,
    input  wire [24:0] addr,            // dirección de byte (palabras alineadas)
    input  wire [31:0] wdata,
    output wire [31:0] rdata,
    output wire        wbusy,
    output wire        rbusy,
    // memorias y decodificador
    output wire        sclk_o,          // SCLK, pin 6 de las memorias
    inout  wire [3:0]  sio_io,          // SIO3..SIO0, pines 7, 3, 2, 5
    output reg         ce_n_o,          // -> SN74HCS138 G0# (pin 4)
    output reg  [1:0]  sel_o            // -> SN74HCS138 A1 (pin 2), A0 (pin 1)
);
    // ------------------------------------------------------- señales internas
    // INICIALIZACIÓN
    wire        i_busy, i_init_done, i_ce_on, i_ce_off, i_sel_ld_chip, i_sel_clr, i_qpi_set;
    wire [1:0]  i_chip;
    wire        i_t_go, i_start;
    wire [1:0]  i_t_sel, i_dir;
    wire [2:0]  i_d_sel;
    wire [3:0]  i_ciclos;
    wire [31:0] dato_cmd;
    // ACCESO
    wire [24:0] addr_r;
    wire [31:0] wdata_r;
    wire        we_r;
    wire [31:0] dato_op;
    wire        a_sel_ld_dec, a_ce_on, a_ce_off, a_t_go, a_start, a_go_dir, go_esc, go_lec;
    wire [1:0]  a_t_sel, a_dir;
    wire [2:0]  a_d_sel;
    wire [3:0]  a_ciclos;
    // DECODIFICACIÓN
    wire [1:0]  sel;
    // DIRECCIONAMIENTO
    wire        done_dir, d_start;
    wire [1:0]  d_dir;
    wire [2:0]  d_d_sel;
    wire [3:0]  d_ciclos;
    wire [31:0] dato_a;
    // ESCRITURA
    wire        done_esc, w_go_pau, w_start;
    wire [1:0]  w_dir;
    wire [2:0]  w_d_sel;
    wire [3:0]  w_ciclos;
    wire [31:0] dato_ptx;
    // LECTURA
    wire        done_lec, l_go_pau, l_start;
    wire [1:0]  l_dir;
    wire [2:0]  l_d_sel;
    wire [3:0]  l_ciclos;
    wire [31:0] palabra;
    // PAUSA_CEM
    wire        done_pau, p_ce_on, p_ce_off, p_t_go, p_start, p_go_dir;
    wire [1:0]  p_t_sel, p_dir;
    wire [2:0]  p_d_sel;
    wire [3:0]  p_ciclos;
    // métodos
    wire        t_go, T_DONE, start, DONE, go_dir, go_pau, en, sclk_tick, t_cem;
    wire [1:0]  t_sel, dir;
    wire [2:0]  d_sel;
    wire [3:0]  ciclos;
    wire [31:0] sr;
    // registros compartidos
    reg         qpi;
    wire        ce_on, ce_off, sel_clr, sel_ld_chip, sel_ld_dec, qpi_set;

    // ------------------------------------------------ llamadas combinadas (OR)
    assign t_go    = i_t_go   | a_t_go   | p_t_go;
    assign t_sel   = i_t_sel  | a_t_sel  | p_t_sel;
    assign start   = i_start  | a_start  | d_start  | w_start  | l_start  | p_start;
    assign dir     = i_dir    | a_dir    | d_dir    | w_dir    | l_dir    | p_dir;
    assign d_sel   = i_d_sel  | a_d_sel  | d_d_sel  | w_d_sel  | l_d_sel  | p_d_sel;
    assign ciclos  = i_ciclos | a_ciclos | d_ciclos | w_ciclos | l_ciclos | p_ciclos;
    assign go_dir  = a_go_dir | p_go_dir;
    assign go_pau  = w_go_pau | l_go_pau;
    assign ce_on   = i_ce_on  | a_ce_on  | p_ce_on;
    assign ce_off  = i_ce_off | a_ce_off | p_ce_off;
    assign sel_clr     = i_sel_clr;
    assign sel_ld_chip = i_sel_ld_chip;
    assign sel_ld_dec  = a_sel_ld_dec;
    assign qpi_set     = i_qpi_set;

    // --------------------------------------------------- registros compartidos
    always @(posedge clk) begin         // ce_n_o: SET = ce_off, CLR = ce_on
        if (reset)       ce_n_o <= 1'b1;
        else if (ce_off) ce_n_o <= 1'b1;               // ce_n_o = 1 (LIBERAR_CHIP)
        else if (ce_on)  ce_n_o <= 1'b0;               // ce_n_o = 0 (ACTIVAR_CHIP)
    end

    always @(posedge clk) begin         // sel_o: CLR, LD_CHIP, LD_DEC
        if (reset)            sel_o <= 2'b00;
        else if (sel_clr)     sel_o <= 2'b00;          // sel_o = 00
        else if (sel_ld_chip) sel_o <= i_chip;         // sel_o = chip
        else if (sel_ld_dec)  sel_o <= sel;            // sel_o = sel
    end

    always @(posedge clk) begin         // qpi: SET
        if (reset)        qpi <= 1'b0;
        else if (qpi_set) qpi <= 1'b1;                 // qpi = 1
    end

    // --------------------------------------------------- UNIDAD DE CONTROL
    inicializacion u_inicializacion (
        .clk(clk), .reset(reset),
        .busy_i(i_busy), .init_done(i_init_done),
        .ce_on(i_ce_on), .ce_off(i_ce_off),
        .sel_ld_chip(i_sel_ld_chip), .sel_clr(i_sel_clr), .chip(i_chip), .qpi_set(i_qpi_set),
        .t_go(i_t_go), .t_sel(i_t_sel), .T_DONE(T_DONE),
        .start(i_start), .dir(i_dir), .d_sel(i_d_sel), .ciclos(i_ciclos),
        .dato_cmd(dato_cmd), .DONE(DONE)
    );

    acceso u_acceso (
        .clk(clk), .reset(reset),
        .cs(cs), .rd(rd), .wr(wr), .addr(addr), .wdata(wdata),
        .rdata(rdata), .wbusy(wbusy), .rbusy(rbusy),
        .init_done(i_init_done), .busy_i(i_busy),
        .addr_r(addr_r), .wdata_r(wdata_r), .we_r(we_r), .dato_op(dato_op),
        .sel_ld_dec(a_sel_ld_dec), .ce_on(a_ce_on), .ce_off(a_ce_off),
        .t_go(a_t_go), .t_sel(a_t_sel), .T_DONE(T_DONE),
        .start(a_start), .dir(a_dir), .d_sel(a_d_sel), .ciclos(a_ciclos), .DONE(DONE),
        .go_dir(a_go_dir), .done_dir(done_dir),
        .go_esc(go_esc), .done_esc(done_esc),
        .go_lec(go_lec), .done_lec(done_lec),
        .palabra(palabra)
    );

    decodificacion u_decodificacion (
        .addr_r(addr_r), .sel(sel)
    );

    direccionamiento u_direccionamiento (
        .clk(clk), .reset(reset),
        .go_dir(go_dir), .done_dir(done_dir),
        .addr_r(addr_r), .dato_a(dato_a),
        .start(d_start), .dir(d_dir), .d_sel(d_d_sel), .ciclos(d_ciclos), .DONE(DONE)
    );

    escritura u_escritura (
        .clk(clk), .reset(reset),
        .go_esc(go_esc), .done_esc(done_esc),
        .wdata_r(wdata_r), .dato_ptx(dato_ptx),
        .go_pau(w_go_pau), .done_pau(done_pau),
        .start(w_start), .dir(w_dir), .d_sel(w_d_sel), .ciclos(w_ciclos), .DONE(DONE)
    );

    lectura #(.N_DUMMY(N_DUMMY)) u_lectura (
        .clk(clk), .reset(reset),
        .go_lec(go_lec), .done_lec(done_lec),
        .sr(sr), .palabra(palabra),
        .go_pau(l_go_pau), .done_pau(done_pau),
        .start(l_start), .dir(l_dir), .d_sel(l_d_sel), .ciclos(l_ciclos), .DONE(DONE)
    );

    pausa_cem #(.N_DUMMY(N_DUMMY)) u_pausa_cem (
        .clk(clk), .reset(reset),
        .go_pau(go_pau), .done_pau(done_pau),
        .t_cem(t_cem), .we_r(we_r),
        .ce_off(p_ce_off), .ce_on(p_ce_on),
        .t_go(p_t_go), .t_sel(p_t_sel), .T_DONE(T_DONE),
        .start(p_start), .dir(p_dir), .d_sel(p_d_sel), .ciclos(p_ciclos), .DONE(DONE),
        .go_dir(p_go_dir), .done_dir(done_dir)
    );

    // ------------------------------------------------------------- métodos
    serial u_serial (
        .clk(clk), .reset(reset),
        .start(start), .dir(dir), .d_sel(d_sel), .ciclos(ciclos), .DONE(DONE),
        .dato_cmd(dato_cmd), .dato_op(dato_op), .dato_a(dato_a), .dato_ptx(dato_ptx),
        .qpi(qpi), .en(en), .sclk_tick(sclk_tick),
        .sr(sr), .sclk_o(sclk_o), .sio_io(sio_io)
    );

    espera #(.T_PWR(T_PWR), .T_DEC(T_DEC), .T_GAP(T_GAP), .T_CPH(T_CPH)) u_espera (
        .clk(clk), .reset(reset),
        .t_go(t_go), .t_sel(t_sel), .T_DONE(T_DONE)
    );

    reloj #(.DIV_H(DIV_H)) u_reloj (                   // P2
        .clk(clk), .reset(reset),
        .en(en), .sclk_tick(sclk_tick)
    );

    vigilante_cem #(.T_CEM_LIM(T_CEM_LIM)) u_vigilante_cem (   // P3
        .clk(clk), .reset(reset),
        .ce_n_o(ce_n_o), .t_cem(t_cem)
    );

endmodule
`default_nettype wire
