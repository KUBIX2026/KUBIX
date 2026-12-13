`timescale 1ns / 100ps

// =============================================================================
// Bench: SOC con la SPI-RAM como RAM (-DSPIRAM) + modelo de la flash de
// arranque (lee flash.hex) + modelos de las 4 APS6404L y del SN74HCS138.
//
// El firmware arranca desde la flash en 0x00820000 y usa la SPI-RAM para la
// pila y los datos. El bench muestra lo que el firmware escribe en la UART
// y termina:
//  - con PASS si aparece "SPIRAM-RAM: PASS" (firmware/PROGRAMS/spiram_test.c)
//    y los modelos de las memorias no vieron violaciones de protocolo;
//  - con FAIL si aparece "SPIRAM-RAM: FAIL", hay violaciones o se agota el
//    tiempo (NCYCLES).
// Con +JUEGOS no espera ese texto: corre NCYCLES ciclos (o +CICLOS=n) e
// informa la actividad del panel HUB75, para correr main.c (los juegos).
// Sin -DSPIRAM el SOC usa la BRAM y el bench sirve de referencia.
// =============================================================================
module bench_quark_flash_spiram;

  localparam NCYCLES = 4_000_000;   // ~148 ms a 27 MHz

  reg clk = 1'b0;
  reg resetn = 1'b0;
  always #18.52 clk = ~clk;         // ~27 MHz

  wire       LEDS, TXD, LP_CLK, LATCH, NOE;
  wire [4:0] ROW;
  wire [2:0] RGB0, RGB1;
  wire       spi_clk, spi_mosi, spi_cs_n, spi_miso;
  wire       nes_latch, nes_clock;
  reg        RXD = 1'b1;            // UART en reposo
  wire       i2c_scl, i2c_sda;          // I2C en reposo (drenador abierto)
  pullup (i2c_scl);  pullup (i2c_sda);

`ifdef SPIRAM
  wire       spiram_sclk, spiram_ce_n;
  wire [1:0] spiram_sel;
  wire [3:0] spiram_sio;
  wire [7:0] y_n;
`endif

  SOC #(.UART_CLK_FREQ(27000000)) dut (
      .clk(clk),
      .resetn(resetn),
      .LEDS(LEDS),
      .RXD(RXD),
      .TXD(TXD),
      .LP_CLK(LP_CLK),
      .LATCH(LATCH),
      .NOE(NOE),
      .ROW(ROW),
      .RGB0(RGB0),
      .RGB1(RGB1),
      .spi_clk(spi_clk),
      .spi_mosi(spi_mosi),
      .spi_miso(spi_miso),
      .spi_cs_n(spi_cs_n),
      .nes_latch(nes_latch),
      .nes_clock(nes_clock),
      .nes_data(1'b1),              // mando NES sin botones
      .ps2_clk(1'b1),               // PS/2 en reposo
      .ps2_dat(1'b1),
      .i2c_scl(i2c_scl),
      .i2c_sda(i2c_sda),
      .i2s_bclk(),
      .i2s_lrclk(),
      .i2s_sd(),
      .MAX7219_DIN(),
      .MAX7219_CLK(),
      .MAX7219_CS()
`ifdef SPIRAM
     ,.spiram_sclk(spiram_sclk),
      .spiram_sio(spiram_sio),
      .spiram_ce_n(spiram_ce_n),
      .spiram_sel(spiram_sel)
`endif
  );

  bench_boot_flash_model flash_model (
      .CLK(spi_clk),
      .CS_N(spi_cs_n),
      .MOSI(spi_mosi),
      .MISO(spi_miso)
  );

`ifdef SPIRAM
  // Módulo de la SPI-RAM: 138 con A2 = 0, G1 = 1, G2B# = 0; Y0..Y3 -> CE#.
  // MEM_BITS = 22 (4 MB) en la memoria 0: cubre toda la RAM que usa el código.
  sn74hcs138_modelo dec (.a0(spiram_sel[0]), .a1(spiram_sel[1]), .a2(1'b0),
                         .g1(1'b1), .g2a_n(spiram_ce_n), .g2b_n(1'b0), .y_n(y_n));
  aps6404l_modelo #(.ID(0), .MEM_BITS(22)) m0 (.ce_n(y_n[0]), .sclk(spiram_sclk), .sio(spiram_sio));
  aps6404l_modelo #(.ID(1)) m1 (.ce_n(y_n[1]), .sclk(spiram_sclk), .sio(spiram_sio));
  aps6404l_modelo #(.ID(2)) m2 (.ce_n(y_n[2]), .sclk(spiram_sclk), .sio(spiram_sio));
  aps6404l_modelo #(.ID(3)) m3 (.ce_n(y_n[3]), .sclk(spiram_sclk), .sio(spiram_sio));
  pullup (spiram_sio[0]);  pullup (spiram_sio[1]);
  pullup (spiram_sio[2]);  pullup (spiram_sio[3]);
`endif

  // ---------------- Texto de la UART ----------------
  // Mismo criterio que la impresión de SOC.v, pero solo el registro de dato
  // (offset 0x08): las escrituras del registro de control no son texto.
  reg [8*16-1:0] ultimos = 0;
  reg            fin = 1'b0, pasa = 1'b0;
  always @(posedge clk) begin
    if (dut.cs[5] && dut.wr && dut.mem_addr[4:0] == 5'h08) begin
      ultimos = {ultimos[8*15-1:0], dut.mem_wdata[7:0]};
      if (ultimos == "SPIRAM-RAM: PASS") begin fin = 1'b1; pasa = 1'b1; end
      if (ultimos == "SPIRAM-RAM: FAIL") begin fin = 1'b1; pasa = 1'b0; end
    end
  end

  // ---------------- Monitor del panel ----------------
  integer latch_count = 0, rgb_hits = 0;
  always @(posedge LATCH) latch_count = latch_count + 1;
  always @(posedge LP_CLK) if (|RGB0 || |RGB1) rgb_hits = rgb_hits + 1;

  // Escrituras del firmware al panel: cuántas y cuándo fue la última
  // (con +TRAZA_PANEL, además, la lista de escrituras en panel_traza.txt).
  integer panel_escrituras = 0, f_traza = 0;
  real    t_ultimo_panel = 0.0;
  initial if ($test$plusargs("TRAZA_PANEL")) f_traza = $fopen("panel_traza.txt");
  always @(posedge clk)
    if (dut.cs[8] && dut.wr) begin
      panel_escrituras = panel_escrituras + 1;
      t_ultimo_panel   = $realtime;
      if (f_traza != 0) $fdisplay(f_traza, "%h %h", dut.mem_addr, dut.mem_wdata);
    end

  // Accesos a la RAM (para comparar con la BRAM)
  integer ram_lecturas = 0, ram_escrituras = 0;
  always @(posedge clk) begin
    if (dut.cs[0] && dut.mem_rstrb) ram_lecturas = ram_lecturas + 1;
    if (dut.cs[0] && (|dut.mem_wmask)) ram_escrituras = ram_escrituras + 1;
  end

  integer ciclos, n, errores_modelos;
  reg     juegos;
  initial begin
    if (!$value$plusargs("CICLOS=%d", ciclos)) ciclos = NCYCLES;
    juegos = $test$plusargs("JUEGOS");
    repeat (100) @(posedge clk);
    resetn = 1'b1;
    n = 0;
    while (n < ciclos && !(fin && !juegos)) begin
      @(posedge clk);
      n = n + 1;
    end
    repeat (20) @(posedge clk);
`ifdef SPIRAM
    errores_modelos = m0.errores + m1.errores + m2.errores + m3.errores + dec.errores;
`else
    errores_modelos = 0;
`endif
    $display("");
    $display("INFO: %0.2f ms simulados; RAM: %0d lecturas, %0d escrituras; panel: %0d LATCH, %0d pixeles encendidos",
             $realtime / 1.0e6, ram_lecturas, ram_escrituras, latch_count, rgb_hits);
`ifdef SPIRAM
    $display("INFO: bytes escritos en las memorias: %0d %0d %0d %0d",
             m0.n_escritos, m1.n_escritos, m2.n_escritos, m3.n_escritos);
`endif
    if (juegos) begin
      // Imagen del panel al final, para comparar dos corridas (BRAM y SPI-RAM)
      $writememh("panel_fondo.hex", dut.hub75_display.MEM.BACKGROUND_MEM);
      $writememh("panel_sprites.hex", dut.hub75_display.MEM.SPRITE_MEM);
      $display("INFO: %0d escrituras al panel; la ultima a los %0.2f ms (panel_fondo.hex, panel_sprites.hex)",
               panel_escrituras, t_ultimo_panel / 1.0e6);
      $display("FIN: corrida de %0d ciclos (+JUEGOS)", n);
    end
    else if (!fin)
      $display("FAIL: tiempo agotado sin \"SPIRAM-RAM: PASS/FAIL\"");
    else if (!pasa)
      $display("FAIL: el firmware informo SPIRAM-RAM: FAIL");
    else if (errores_modelos != 0)
      $display("FAIL: %0d violaciones de protocolo o de tiempos en los modelos", errores_modelos);
    else
      $display("PASS: SOC + flash de arranque + SPI-RAM como RAM (spiram_test.c)");
    $finish;
  end

endmodule


// ============================================================
// Modelo de SPI flash, modo 0, comandos 0x03 y 0x0B (el mismo de
// bench_quark_flash.v, con otro nombre para poder compilar ambos).
// Carga flash.hex: un byte hexadecimal por línea, con "@20000"
// como primera línea para colocar el firmware en el offset 0x20000.
// ============================================================
module bench_boot_flash_model (
    input  wire CLK,
    input  wire CS_N,
    input  wire MOSI,
    output reg  MISO
);
  localparam SIZE = 1 << 22;       // 4 MB
  localparam PH_CMD = 2'd0, PH_ADDR = 2'd1, PH_DUMMY = 2'd2, PH_DATA = 2'd3;

  reg [7:0] mem [0:SIZE-1];
  integer   i;
  initial begin
    for (i = 0; i < SIZE; i = i + 1) mem[i] = 8'hFF;
    $readmemh("flash.hex", mem);
  end

  reg [1:0]  ph = PH_CMD;
  reg [4:0]  nb = 0;
  reg [7:0]  sh = 0;
  reg [7:0]  cmd = 0;
  reg [21:0] a = 0;
  reg [7:0]  dout = 0;
  reg [2:0]  ob = 7;

  always @(negedge CS_N) begin
    ph = PH_CMD; nb = 0; sh = 0;
  end

  always @(posedge CLK) begin
    if (!CS_N) begin
      case (ph)
        PH_CMD: begin
          sh = {sh[6:0], MOSI};
          nb = nb + 1;
          if (nb == 8) begin
            cmd = sh; nb = 0; ph = PH_ADDR;
          end
        end
        PH_ADDR: begin
          a  = {a[20:0], MOSI};
          nb = nb + 1;
          if (nb == 24) begin
            nb = 0;
            if (cmd == 8'h0B) begin
              ph = PH_DUMMY;
            end else if (cmd == 8'h03) begin
              ph = PH_DATA; dout = mem[a]; ob = 7;
            end else begin
              $display("[flash] AVISO: comando no soportado %h", cmd);
              ph = PH_DUMMY;
            end
          end
        end
        PH_DUMMY: begin
          nb = nb + 1;
          if (nb == 8) begin
            nb = 0; ph = PH_DATA; dout = mem[a]; ob = 7;
          end
        end
        default: ;
      endcase
    end
  end

  always @(negedge CLK) begin
    if (!CS_N && ph == PH_DATA) begin
      MISO = dout[ob];
      if (ob == 0) begin
        a = a + 1;
        dout = mem[a];
        ob = 7;
      end else begin
        ob = ob - 1;
      end
    end
  end

endmodule
