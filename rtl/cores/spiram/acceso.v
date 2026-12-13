`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// acceso.v
// Bloque B7 (ACCESO) · Diagrama de estados E7_ACCESO
// Funcional 6_ACCESO (con 12_ACTIVAR_CHIP y 13_LIBERAR_CHIP en línea)
// Etapa 2 de P1 (bucle permanente): atiende cada petición de lectura o
// escritura de una palabra de 32 bits. Incluye la captura de la petición,
// el registro OP, el registro rdata y la lógica wbusy / rbusy.
// =============================================================================
module acceso (
    input  wire        clk,
    input  wire        reset,
    // caja negra (interfaz de petición)
    input  wire        cs,
    input  wire        rd,
    input  wire        wr,
    input  wire [24:0] addr,
    input  wire [31:0] wdata,
    output reg  [31:0] rdata,
    output wire        wbusy,
    output wire        rbusy,
    // INICIALIZACIÓN
    input  wire        init_done,
    input  wire        busy_i,
    // registros de la petición (hacia las otras funciones)
    output reg  [24:0] addr_r,
    output reg  [31:0] wdata_r,
    output reg         we_r,
    output wire [31:0] dato_op,         // {OP, 24'b0}
    // registros compartidos
    output wire        sel_ld_dec,
    output wire        ce_on,
    output wire        ce_off,
    // ESPERA
    output wire        t_go,
    output reg  [1:0]  t_sel,
    input  wire        T_DONE,
    // SERIAL
    output wire        start,
    output reg  [1:0]  dir,
    output reg  [2:0]  d_sel,
    output reg  [3:0]  ciclos,
    input  wire        DONE,
    // DIRECCIONAMIENTO, ESCRITURA y LECTURA
    output wire        go_dir,
    input  wire        done_dir,
    output wire        go_esc,
    input  wire        done_esc,
    output wire        go_lec,
    input  wire        done_lec,
    input  wire [31:0] palabra          // <- LECTURA
);
    localparam SEL_DEC = 2'b01, SEL_CPH = 2'b11;
    localparam TX = 2'b00;
    localparam D_CERO = 3'b000, D_OP = 3'b010;
    localparam [7:0] OP_RD = 8'hEB,     // lectura rápida QPI
                     OP_WR = 8'h38;     // escritura QPI

    // ------------------------------------------------------------------ datapath
    wire       req;                     // cs AND (rd OR wr)
    reg  [7:0] OP;                      // registro OP
    wire       cap_ld, busy_a, a_idle, a_init, op_ld, rdata_ld;

    assign req     = cs & (rd | wr);
    assign dato_op = {OP, 24'd0};       // cables {OP, 24'b0}

    always @(posedge clk) begin         // addr_r = addr ; wdata_r = wdata ; we_r = wr
        if (reset) begin
            addr_r  <= 25'd0;
            wdata_r <= 32'd0;
            we_r    <= 1'b0;
        end else if (cap_ld) begin
            addr_r  <= addr;
            wdata_r <= wdata;
            we_r    <= wr;
        end
    end

    always @(posedge clk) begin         // OP = we_r ? OP_WR : OP_RD  (MUX OP)
        if (reset)      OP <= 8'h00;
        else if (op_ld) OP <= we_r ? OP_WR : OP_RD;
    end

    always @(posedge clk) begin         // rdata = palabra
        if (reset)         rdata <= 32'd0;
        else if (rdata_ld) rdata <= palabra;
    end

    // wbusy / rbusy (asignaciones de INICIALIZACIÓN y ACCESO). El término
    // a_init mantiene ocupado mientras ACCESO todavía no puede capturar
    // (INICIALIZACIÓN ya bajó busy_i en I_END, pero ACCESO sigue en A_INIT).
    assign wbusy = busy_i | a_init | (busy_a &  we_r) | (a_idle & req & wr);
    assign rbusy = busy_i | a_init | (busy_a & ~we_r) | (a_idle & req & rd);

    // -------------------------------------------------------- CTRL_ACCESO (E7)
    localparam A_INIT  = 4'd0,  A_IDLE  = 4'd1,  A_SEL   = 4'd2,  A_CE    = 4'd3,
               A_CE_W  = 4'd4,  A_OP    = 4'd5,  A_OP_W  = 4'd6,  A_DIR   = 4'd7,
               A_DIR_W = 4'd8,  A_ESC   = 4'd9,  A_ESC_W = 4'd10, A_LEC   = 4'd11,
               A_LEC_W = 4'd12, A_RD    = 4'd13, A_CLOSE = 4'd14, A_CPH_W = 4'd15;
    reg [3:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= A_INIT;
        else case (estado)
            A_INIT : if (init_done) estado <= A_IDLE;    // FIN -> ACCESO
            A_IDLE : if (req)       estado <= A_SEL;     // rombo cs AND (rd OR wr) ?
            A_SEL  :                estado <= A_CE;      // sel = DECODIFICACIÓN(addr_r)
            A_CE   :                estado <= A_CE_W;    // ACTIVAR_CHIP()
            A_CE_W : if (T_DONE)    estado <= A_OP;
            A_OP   :                estado <= A_OP_W;    // SERIAL(TX, {OP, 24'b0}, 2)
            A_OP_W : if (DONE)      estado <= A_DIR;
            A_DIR  :                estado <= A_DIR_W;   // DIRECCIONAMIENTO(addr_r)
            A_DIR_W: if (done_dir)  estado <= we_r ? A_ESC : A_LEC;   // rombo we_r == 1 ?
            A_ESC  :                estado <= A_ESC_W;   // ESCRITURA(...)
            A_ESC_W: if (done_esc)  estado <= A_CLOSE;
            A_LEC  :                estado <= A_LEC_W;   // palabra = LECTURA(...)
            A_LEC_W: if (done_lec)  estado <= A_RD;
            A_RD   :                estado <= A_CLOSE;   // rdata = palabra
            A_CLOSE:                estado <= A_CPH_W;   // LIBERAR_CHIP(T_CPH)
            A_CPH_W: if (T_DONE)    estado <= A_IDLE;
            default:                estado <= A_INIT;
        endcase
    end

    // Salidas de Moore
    assign a_idle     = (estado == A_IDLE);
    assign a_init     = (estado == A_INIT);
    assign cap_ld     = (estado == A_IDLE);
    assign busy_a     = (estado != A_INIT) && (estado != A_IDLE);
    assign sel_ld_dec = (estado == A_SEL);
    assign op_ld      = (estado == A_SEL);
    assign ce_on      = (estado == A_CE);
    assign ce_off     = (estado == A_CLOSE);
    assign t_go       = (estado == A_CE) | (estado == A_CLOSE);
    assign start      = (estado == A_OP);
    assign go_dir     = (estado == A_DIR);
    assign go_esc     = (estado == A_ESC);
    assign go_lec     = (estado == A_LEC);
    assign rdata_ld   = (estado == A_RD);

    always @(*) begin
        t_sel = 2'b00;  dir = TX;  d_sel = D_CERO;  ciclos = 4'd0;
        case (estado)
            A_CE   : t_sel = SEL_DEC;
            A_CLOSE: t_sel = SEL_CPH;
            A_OP   : begin dir = TX; d_sel = D_OP; ciclos = 4'd2; end
            default: ;
        endcase
    end

endmodule
`default_nettype wire
