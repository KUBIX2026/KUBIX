`timescale 1ns / 1ps
// =============================================================================
// bench_audio: SoC completo + flash SPI + receptor I2S + receptor UART.
// -----------------------------------------------------------------------------
// Corre firmware/PROGRAMS/audio_test.c desde la flash (offset 0x20000) con el
// mismo SOC.v que va a la Tang Nano 9K y comprueba el camino entero:
//   codigo en la flash -> hal_sonido -> registros de perip_i2s -> pines I2S.
//
//   make sim_audio          (desde rtl/; compila el firmware con -DSIMULACION)
//
// Imprime lo que el firmware manda por la UART (57 600 baud) y escribe en
// build/sim_audio/i2s_muestras.txt la muestra u8 de cada trama I2S (canal
// izquierdo, byte alto + 128). check_audio.py busca ahi SONIDO_beep completo.
// =============================================================================
module bench_audio;
  initial begin $dumpfile("audio.fst"); $dumpvars(0,bench_audio); end
  localparam integer NCICLOS_MAX = 14_000_000;   // ~0.52 s a 27 MHz
  localparam integer CICLOS_BIT  = 469;          // 27 MHz / 57 600 baud = 468.75

  reg clk = 1'b0;
  reg resetn = 1'b0;
  always #18.519 clk = ~clk;                      // 27.000 MHz (periodo 37.038 ns)

  wire LEDS, TXD, LP_CLK, LATCH, NOE, nes_latch, nes_clock, DISPLAY_TXD;
  wire MAX7219_DIN, MAX7219_CLK, MAX7219_CS, sio_so;
  wire [4:0] ROW;
  wire [2:0] RGB0, RGB1;
  wire spi_clk, spi_mosi, spi_cs_n, spi_miso;
  wire i2s_bclk, i2s_lrclk, i2s_sd;
  tri1 mouse_ps2_clk, mouse_ps2_dat, i2c_scl, i2c_sda, sio_sc;

  SOC #(.UART_CLK_FREQ(27000000)) cores (
      .clk(clk), .resetn(resetn), .LEDS(LEDS), .RXD(1'b1), .TXD(TXD),
      .LP_CLK(LP_CLK), .LATCH(LATCH), .NOE(NOE), .ROW(ROW), .RGB0(RGB0), .RGB1(RGB1),
      .spi_clk(spi_clk), .spi_mosi(spi_mosi), .spi_miso(spi_miso), .spi_cs_n(spi_cs_n),
      .nes_latch(nes_latch), .nes_clock(nes_clock), .nes_data(1'b1),
      .ps2_clk(1'b1), .ps2_dat(1'b1),
      .mouse_ps2_clk(mouse_ps2_clk), .mouse_ps2_dat(mouse_ps2_dat),
      .i2c_scl(i2c_scl), .i2c_sda(i2c_sda),
      .i2s_bclk(i2s_bclk), .i2s_lrclk(i2s_lrclk), .i2s_sd(i2s_sd),
      .MAX7219_DIN(MAX7219_DIN), .MAX7219_CLK(MAX7219_CLK), .MAX7219_CS(MAX7219_CS),
      .DISPLAY_TXD(DISPLAY_TXD),
      .sio_sc(sio_sc), .sio_so(sio_so), .sio_si(1'b1)
  );

  // Modelo de la flash (bench_quark_flash.v): lee flash.hex del directorio actual
  bench_spi_flash_model firmware (
      .CLK(spi_clk), .CS_N(spi_cs_n), .MOSI(spi_mosi), .MISO(spi_miso)
  );

  // ---------------- Receptor I2S (formato I2S, 16 bits por canal) ----------------
  // SD se lee en el flanco de subida de BCLK; el MSB llega 1 BCLK despues del
  // cambio de LRCLK. Al pasar LRCLK de 1 a 0 los ultimos 32 bits son {L, R}.
  reg [31:0] sh = 0;
  reg        lr_prev = 1'b0;
  integer    nbits = 0, tramas = 0, malas = 0, f_muestras;
  real       t_trama_ant = 0.0, periodo_lr = 0.0;
  always @(posedge i2s_bclk) begin
    sh = {sh[30:0], i2s_sd};
    nbits = nbits + 1;
    if (i2s_lrclk !== lr_prev) begin
      if (nbits != 16 && tramas > 0) malas = malas + 1;
      if (lr_prev === 1'b1 && i2s_lrclk === 1'b0) begin
        // canal izquierdo = sh[31:16]; la muestra u8 es el byte alto + 128
        $fdisplay(f_muestras, "%0d", (sh[31:24] ^ 8'h80));
        if (tramas > 0) periodo_lr = $realtime - t_trama_ant;
        t_trama_ant = $realtime;
        tramas = tramas + 1;
      end
      nbits = 0;
    end
    lr_prev = i2s_lrclk;
  end

  // ---------------- Receptor UART (8N1) ----------------
  reg [7:0] c;
  reg [63:0] ultimos = 0;                 // ultimos 8 caracteres, para ver el final
  integer k, fin_visto = 0;
  initial begin
    forever begin
      @(negedge TXD);
      repeat (CICLOS_BIT / 2) @(posedge clk);
      for (k = 0; k < 8; k = k + 1) begin
        repeat (CICLOS_BIT) @(posedge clk);
        c[k] = TXD;
      end
      repeat (CICLOS_BIT) @(posedge clk);   // bit de parada
      $write("%c", c);
      ultimos = {ultimos[55:0], c};
      if (ultimos[55:0] == "fallas)") fin_visto = 1;
    end
  end

  integer n;
  initial begin
    f_muestras = $fopen("i2s_muestras.txt", "w");
    repeat (100) @(posedge clk);
    resetn = 1'b1;
    for (n = 0; n < NCICLOS_MAX && !fin_visto; n = n + 1) @(posedge clk);
    repeat (CICLOS_BIT * 12) @(posedge clk);   // deja salir el salto de linea
    $display("");
    $display("------------- bench_audio -------------");
    $display("ciclos simulados : %0d (%0.1f ms)", n, n / 27000.0);
    $display("tramas I2S       : %0d, semitramas mal formadas: %0d", tramas, malas);
    $display("periodo LRCLK    : %0.1f ns -> Fs = %0.1f Hz", periodo_lr,
             periodo_lr > 0.0 ? 1.0e9 / periodo_lr : 0.0);
    if (!fin_visto) $display("FALLA: el firmware no termino (sin 'fallas)' por la UART)");
    $fclose(f_muestras);
    $finish;
  end
endmodule
