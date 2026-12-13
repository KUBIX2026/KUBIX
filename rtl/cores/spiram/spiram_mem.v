`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// spiram_mem.v · La SPI-RAM como memoria del procesador
//
// Conecta el bus de memoria de la FemtoRV32 con spiram_ctrl (4 x APS6404L en
// QPI + SN74HCS138) para que la SPI-RAM sea la RAM del SoC: un lw, sw, lb, sb,
// lh o sh a esta ventana es un acceso normal, y el procesador espera con
// mem_rbusy / mem_wbusy mientras dura la trama QPI. spiram_ctrl y sus bloques
// se usan sin cambios.
//
// Lo que agrega este envoltorio:
//  1. Retiene la petición. El procesador da rstrb o wmask un solo ciclo, y
//     spiram_ctrl solo captura peticiones en A_IDLE; durante la inicialización
//     (~163 us después del reset) las ignora. Aquí la petición se guarda y se
//     entrega a spiram_ctrl cuando está libre.
//  2. Escrituras parciales. spiram_ctrl escribe palabras de 32 bits. Un sb o
//     sh (wmask distinto de 4'b1111) se hace como lectura, mezcla de los bytes
//     de wmask y escritura de la palabra completa.
//  3. Alinea la dirección a palabra: la CPU entrega en rdata la palabra
//     completa y elige el byte o la media palabra con addr[1:0].
//
// busy vale 1 desde el ciclo de la petición hasta que el dato está listo (o la
// escritura terminó). Va a mem_rbusy y a mem_wbusy: la CPU revisa mem_wbusy en
// el mismo ciclo en que da wmask, por eso busy incluye el término
// combinacional sel & |wmask.
// =============================================================================
module spiram_mem #(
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
    // bus de memoria de la CPU
    input  wire        sel,             // la dirección cae en la SPI-RAM
    input  wire [24:0] addr,            // dirección de byte
    input  wire        rstrb,           // mem_rstrb
    input  wire [3:0]  wmask,           // mem_wmask
    input  wire [31:0] wdata,           // mem_wdata (bytes ya en su carril)
    output wire [31:0] rdata,           // palabra leída
    output wire        busy,            // -> mem_rbusy y mem_wbusy
    // memorias y decodificador
    output wire        sclk_o,
    inout  wire [3:0]  sio_io,
    output wire        ce_n_o,
    output wire [1:0]  sel_o
);
    localparam M_IDLE = 2'd0,           // sin petición
               M_RDY  = 2'd1,           // espera a que spiram_ctrl esté libre
               M_GO   = 2'd2,           // entrega la petición (un ciclo)
               M_FIN  = 2'd3;           // espera el fin de la trama

    reg  [1:0]  estado;
    reg  [24:0] addr_q;                 // palabra alineada
    reg  [31:0] wdata_q;
    reg  [3:0]  wmask_q;
    reg         escribe;                // fase actual: 1 = escritura, 0 = lectura
    reg         mezcla;                 // lectura previa de una escritura parcial

    wire [31:0] c_rdata;
    wire        c_wbusy, c_rbusy;
    wire        c_libre = !(c_wbusy | c_rbusy);
    wire        pide    = sel & (rstrb | (|wmask));
    wire [31:0] m       = {{8{wmask_q[3]}}, {8{wmask_q[2]}}, {8{wmask_q[1]}}, {8{wmask_q[0]}}};

    always @(posedge clk) begin
        if (reset) begin
            estado  <= M_IDLE;
            addr_q  <= 25'd0;
            wdata_q <= 32'd0;
            wmask_q <= 4'd0;
            escribe <= 1'b0;
            mezcla  <= 1'b0;
        end else case (estado)
            M_IDLE: if (pide) begin
                addr_q  <= {addr[24:2], 2'b00};
                wdata_q <= wdata;
                wmask_q <= wmask;
                escribe <= (wmask == 4'b1111);           // palabra completa: escribe ya
                mezcla  <= (|wmask) & (wmask != 4'b1111); // parcial: lee primero
                estado  <= M_RDY;
            end
            M_RDY:  if (c_libre) estado <= M_GO;         // spiram_ctrl en A_IDLE
            M_GO:   estado <= M_FIN;                     // spiram_ctrl la captura
            M_FIN:  if (c_libre) begin                   // de vuelta en A_IDLE
                if (mezcla) begin                        // une los bytes nuevos
                    wdata_q <= (c_rdata & ~m) | (wdata_q & m);
                    escribe <= 1'b1;
                    mezcla  <= 1'b0;
                    estado  <= M_GO;
                end else
                    estado  <= M_IDLE;
            end
        endcase
    end

    assign busy  = (estado != M_IDLE) | pide;
    assign rdata = c_rdata;

    // La petición se entrega solo en M_GO; en M_RDY y M_FIN cs = 0, así
    // spiram_ctrl no sale de A_IDLE por su cuenta.
    spiram_ctrl #(
        .DIV_H(DIV_H), .T_PWR(T_PWR), .T_DEC(T_DEC), .T_GAP(T_GAP),
        .T_CPH(T_CPH), .T_CEM_LIM(T_CEM_LIM), .N_DUMMY(N_DUMMY)
    ) ctrl (
        .clk(clk),
        .reset(reset),
        .cs(estado == M_GO),
        .rd((estado == M_GO) & !escribe),
        .wr((estado == M_GO) &  escribe),
        .addr(addr_q),
        .wdata(wdata_q),
        .rdata(c_rdata),
        .wbusy(c_wbusy),
        .rbusy(c_rbusy),
        .sclk_o(sclk_o),
        .sio_io(sio_io),
        .ce_n_o(ce_n_o),
        .sel_o(sel_o)
    );
endmodule
`default_nettype wire
