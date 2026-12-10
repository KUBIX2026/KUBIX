`timescale 1ns/1ps

// bench_sio.v
// Simulacion de dos consolas KUBIX (una FPGA por pantalla) unidas por el
// cable del multijugador SIO:
//   consola 1: maestro (SIO_MAESTRO = 1), 12 MHz
//   consola 2: esclavo (SIO_MAESTRO = 0), 12,006 MHz (otro cristal, 500 ppm)
// Cada consola tiene su propia flash con el programa sio_test
// (firmware/PROGRAMS/sio_test.c) y su propia UART. Lo que imprime cada una
// sale con [M] o [E] al principio. La simulacion para cuando el maestro
// imprime "FIN".
//
//   iverilog -g2012 -s bench_sio -o sim bench_sio.v <fuentes del SoC>
//   vvp sim +flash=sio_test.flash.hex

// ---------------- modelo de flash SPI (solo el comando 0x03) ----------------
// MappedSPIFlash.v manda 0x03 + direccion de 24 bits y lee 32 bits.
module flash_sim #(
    parameter OFFSET = 32'h0002_0000      // FLASH_CODE_OFFSET de SOC.v
) (
    input  wire cs_n,
    input  wire sck,
    input  wire mosi,
    output reg  miso
);
    reg [7:0]  mem [0:65535];
    reg [31:0] cmd;
    reg [31:0] n = 0;
    reg [31:0] idx;
    reg [7:0]  b;
    reg [1023:0] archivo;

    initial begin
        miso = 1'b0;
        if (!$value$plusargs("flash=%s", archivo))
            archivo = "sio_test.flash.hex";
        $readmemh(archivo, mem);
    end

    always @(posedge sck or posedge cs_n) begin
        if (cs_n) begin
            n <= 0;
        end else begin
            n <= n + 1;
            if (n < 32) begin
                cmd <= {cmd[30:0], mosi};
            end else begin
                idx = n - 32;
                b = mem[cmd[23:0] - OFFSET + idx / 8];
                miso <= b[7 - (idx % 8)];
            end
        end
    end
endmodule

// ---------------- lector de UART ----------------
module uart_lector #(
    parameter BAUD = 57600,
    parameter [23:0] PREFIJO = "[M]"
) (
    input  wire rx,
    output reg  fin
);
    localparam real BIT_NS = 1.0e9 / BAUD;
    reg [7:0] c;
    reg [8*120-1:0] linea;
    integer i, n;

    initial begin
        fin = 1'b0;
        linea = 0;
        n = 0;
        forever begin
            @(negedge rx);
            #(BIT_NS * 1.5);
            for (i = 0; i < 8; i = i + 1) begin
                c[i] = rx;
                #(BIT_NS);
            end
            if (c == 8'h0A) begin
                if (n > 0) $display("%0s %0s", PREFIJO, linea);
                if (linea[23:0] == "FIN") fin = 1'b1;
                linea = 0;
                n = 0;
            end else if (c != 8'h0D) begin
                linea = {linea[8*119-1:0], c};
                n = n + 1;
            end
        end
    end
endmodule

module bench_sio;

    localparam CLK_HZ = 12_000_000;           // reloj de la iCEBreaker
    localparam BAUD   = 57600;

    reg clk_m = 1'b0;
    reg clk_e = 1'b0;
    reg resetn = 1'b0;
    always #41.6667 clk_m = ~clk_m;           // 12 MHz
    always #41.6458 clk_e = ~clk_e;           // 12,006 MHz

    // cable entre las dos consolas
    wire sc;                                  // SC del maestro al esclavo
    wire m2e;                                 // SO maestro -> SI esclavo
    wire e2m;                                 // SO esclavo -> SI maestro
    pullup (sc);

    wire txd_m, txd_e;
    wire fclk_m, fmosi_m, fmiso_m, fcs_m;
    wire fclk_e, fmosi_e, fmiso_e, fcs_e;

    SOC #(
        .UART_CLK_FREQ(CLK_HZ),
        .UART_BAUD(BAUD),
        .SIO_MAESTRO(1)
    ) consola_m (
        .clk(clk_m), .resetn(resetn), .LEDS(),
        .RXD(1'b1), .TXD(txd_m),
        .LP_CLK(), .LATCH(), .NOE(), .ROW(), .RGB0(), .RGB1(),
        .spi_clk(fclk_m), .spi_mosi(fmosi_m), .spi_miso(fmiso_m), .spi_cs_n(fcs_m),
        .nes_latch(), .nes_clock(), .nes_data(1'b1),
        .ps2_clk(1'b1), .ps2_dat(1'b1),
        .sio_sc(sc), .sio_so(m2e), .sio_si(e2m)
    );

    SOC #(
        .UART_CLK_FREQ(CLK_HZ),
        .UART_BAUD(BAUD),
        .SIO_MAESTRO(0)
    ) consola_e (
        .clk(clk_e), .resetn(resetn), .LEDS(),
        .RXD(1'b1), .TXD(txd_e),
        .LP_CLK(), .LATCH(), .NOE(), .ROW(), .RGB0(), .RGB1(),
        .spi_clk(fclk_e), .spi_mosi(fmosi_e), .spi_miso(fmiso_e), .spi_cs_n(fcs_e),
        .nes_latch(), .nes_clock(), .nes_data(1'b1),
        .ps2_clk(1'b1), .ps2_dat(1'b1),
        .sio_sc(sc), .sio_so(e2m), .sio_si(m2e)
    );

    flash_sim flash_m (.cs_n(fcs_m), .sck(fclk_m), .mosi(fmosi_m), .miso(fmiso_m));
    flash_sim flash_e (.cs_n(fcs_e), .sck(fclk_e), .mosi(fmosi_e), .miso(fmiso_e));

    wire fin_m, fin_e;
    uart_lector #(.BAUD(BAUD), .PREFIJO("[M]")) uart_m (.rx(txd_m), .fin(fin_m));
    uart_lector #(.BAUD(BAUD), .PREFIJO("[E]")) uart_e (.rx(txd_e), .fin(fin_e));

    reg [1023:0] vcd_path;
    initial begin
        if (!$value$plusargs("VCD=%s", vcd_path))
            vcd_path = "bench_sio.vcd";
        $dumpfile(vcd_path);
        $dumpvars(0, bench_sio.sc, bench_sio.m2e, bench_sio.e2m);
        $dumpvars(1, bench_sio.consola_m.sio0);
        $dumpvars(1, bench_sio.consola_e.sio0);
        #1000 resetn = 1'b1;
    end

    initial begin
        wait (fin_m);
        #1000;
        $display("[bench] el maestro termino en %0.1f ms", $realtime / 1.0e6);
        $finish;
    end

    initial begin
        #3_000_000_000;
        $display("[bench] TIEMPO AGOTADO: el maestro no llego a FIN");
        $finish;
    end

endmodule
