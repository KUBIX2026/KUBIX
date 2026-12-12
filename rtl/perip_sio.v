`timescale 1ns/1ps

// perip_sio.v
// Responsable: Julian Gomez
//
// Periferico multijugador SIO para la consola KUBIX (una FPGA por pantalla).
// Manda solo, sin que el programa haga nada, el estado del control NES y del
// teclado PS/2 de esta consola a la otra, y guarda lo que llega de la otra.
// Solo usa 3 pines: SC, SO y SI (mas GND en el cable).
//
// En una consola se sintetiza con IS_MASTER = 1 (maestro) y en la otra con
// IS_MASTER = 0 (esclavo). El maestro arranca una trama cada PERIODO_US
// (1 ms por defecto) y el esclavo responde en la misma trama (full duplex).
//
// Trama de 32 bits, MSB primero:
//   0xAA | 0x01 | NES | PS2
//   NES y PS2 tienen el mismo formato de botones de perip_nes y perip_ps2:
//   bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right (1 = presionado)
//
// Base 0x004B0000 (cs[2] en el SoC de la consola KUBIX)
//   0x00 CTRL       (W) [2] CLR_ERR (borra FRAME_ERR y TIMEOUT)
//   0x04 STATUS     (R) [0] BUSY  [3] FRAME_ERR  [4] TIMEOUT  [5] MASTER  [6] ENLACE
//   0x08 TX_DATA    (R) trama que se esta mandando {0xAA, 0x01, NES, PS2}
//   0x0C RX_DATA    (R) ultima trama valida que llego de la otra consola
//   0x10 NES_REMOTO (R) [7:0] botones del NES de la otra consola
//   0x14 PS2_REMOTO (R) [7:0] botones del teclado de la otra consola
// NES_REMOTO y PS2_REMOTO estan en el mismo offset 0x10 / 0x14 que en los
// perifericos locales, asi que el juego los lee igual.
//
// ENLACE = 1 mientras lleguen tramas validas. Si pasan ENLACE_MS sin ninguna
// (cable suelto o la otra consola apagada) ENLACE baja y NES_REMOTO y
// PS2_REMOTO se leen en 0, para que no quede un boton pegado.
//
// La lectura es registrada igual que en perip_ps2.v: d_out se actualiza en el
// flanco de clk cuando cs = 1 y el CPU lo toma en el siguiente ciclo.

module perip_sio #(
    parameter IS_MASTER  = 1,             // 1 = maestro, 0 = esclavo
    parameter CLK_HZ     = 25_000_000,    // reloj de la FPGA
    parameter PERIODO_US = 1000,          // cada cuanto manda el maestro
    parameter ENLACE_MS  = 20             // tiempo sin tramas para dar el enlace por caido
)(
    input  wire        clk,
    input  wire        reset,
    input  wire [31:0] d_in,
    input  wire        cs,
    input  wire [4:0]  addr,
    input  wire        rd,
    input  wire        wr,
    output reg  [31:0] d_out,

    // estado de los controles de esta consola
    input  wire [7:0]  nes_local,
    input  wire [7:0]  ps2_local,

    // pines hacia la otra FPGA
    output wire        sc_o,    // reloj, solo lo saca el maestro
    input  wire        sc_i,    // reloj, solo lo lee el esclavo
    output wire        so,
    input  wire        si
);

    localparam ADDR_CTRL    = 5'h00;
    localparam ADDR_STATUS  = 5'h04;
    localparam ADDR_TX_DATA = 5'h08;
    localparam ADDR_RX_DATA = 5'h0C;
    localparam ADDR_NES_REM = 5'h10;
    localparam ADDR_PS2_REM = 5'h14;

    localparam [7:0] CMD_CONTROLES = 8'h01;

    localparam PERIODO_CYC = CLK_HZ / 1_000_000 * PERIODO_US;
    localparam ENLACE_CYC  = CLK_HZ / 1000 * ENLACE_MS;

    reg  [23:0] tx_data;
    reg         start_req;
    reg         frame_err;
    reg         timeout_f;
    reg  [7:0]  nes_rem;
    reg  [7:0]  ps2_rem;
    reg         enlace;
    reg  [31:0] cnt_periodo;
    reg  [31:0] cnt_enlace;

    wire        core_busy;
    wire        core_frame_error;
    wire        core_timeout;
    wire        rx_pending;
    wire        overrun;
    wire [31:0] rx_frame;

    wire busy = start_req | core_busy;

    // cada trama que llega se copia de una vez y se libera, el CPU no tiene
    // que hacer ACK
    wire ack_rx = rx_pending;
    wire trama_controles = rx_pending && (rx_frame[23:16] == CMD_CONTROLES);

    always @(posedge clk) begin
        if (reset) begin
            tx_data     <= 24'd0;
            start_req   <= 1'b0;
            frame_err   <= 1'b0;
            timeout_f   <= 1'b0;
            nes_rem     <= 8'd0;
            ps2_rem     <= 8'd0;
            enlace      <= 1'b0;
            cnt_periodo <= 32'd0;
            cnt_enlace  <= 32'd0;
        end else begin
            // lo que se manda se actualiza todo el tiempo; sio_tx lo copia
            // cuando empieza cada trama
            tx_data <= {CMD_CONTROLES, nes_local, ps2_local};

            // el maestro arranca una trama cada PERIODO_US
            if (IS_MASTER) begin
                if (cnt_periodo >= PERIODO_CYC - 1) begin
                    cnt_periodo <= 32'd0;
                    if (!busy)
                        start_req <= 1'b1;
                end else begin
                    cnt_periodo <= cnt_periodo + 32'd1;
                end
            end

            // la peticion se queda hasta que la FSM sale de IDLE
            // (IDLE tambien espera GAP_OK)
            if (core_busy)
                start_req <= 1'b0;

            // trama recibida: se guardan los botones de la otra consola
            if (trama_controles) begin
                nes_rem    <= rx_frame[15:8];
                ps2_rem    <= rx_frame[7:0];
                enlace     <= 1'b1;
                cnt_enlace <= 32'd0;
            end else if (cnt_enlace >= ENLACE_CYC - 1) begin
                enlace     <= 1'b0;
                nes_rem    <= 8'd0;
                ps2_rem    <= 8'd0;
            end else begin
                cnt_enlace <= cnt_enlace + 32'd1;
            end

            // banderas que se quedan en 1 hasta CLR_ERR
            if (cs && wr && (addr == ADDR_CTRL) && d_in[2]) begin
                frame_err <= 1'b0;
                timeout_f <= 1'b0;
            end
            if (core_frame_error)
                frame_err <= 1'b1;
            if (core_timeout)
                timeout_f <= 1'b1;
        end
    end

    // ---------------- lectura registrada ----------------
    always @(posedge clk) begin
        if (reset)
            d_out <= 32'd0;
        else if (cs) begin
            case (addr)
                ADDR_STATUS:  d_out <= {25'd0, enlace, (IS_MASTER != 0), timeout_f,
                                        frame_err, 2'b00, busy};
                ADDR_TX_DATA: d_out <= {8'hAA, tx_data};
                ADDR_RX_DATA: d_out <= rx_frame;
                ADDR_NES_REM: d_out <= {24'd0, nes_rem};
                ADDR_PS2_REM: d_out <= {24'd0, ps2_rem};
                default:      d_out <= 32'd0;   // CTRL se lee en 0
            endcase
        end
    end

    // nucleo SIO: sio_ctrl + sio_tx + sio_rx + sio_count + sio_timing
    sio_top #(
        .IS_MASTER (IS_MASTER),
        .CLK_HZ    (CLK_HZ)
    ) u_sio (
        .clk         (clk),
        .rst         (reset),
        .start       (start_req),
        .tx_data     (tx_data),
        .ack_rx      (ack_rx),
        .busy        (core_busy),
        .frame_error (core_frame_error),
        .timeout     (core_timeout),
        .rx_frame    (rx_frame),
        .rx_pending  (rx_pending),
        .overrun     (overrun),
        .sc_o        (sc_o),
        .sc_i        (sc_i),
        .so          (so),
        .si          (si)
    );

endmodule
