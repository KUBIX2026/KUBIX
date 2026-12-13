`timescale 1ns / 1ps

module SOC #(
    parameter UART_CLK_FREQ = 27000000,
    parameter UART_BAUD         = 57600,
    parameter UART_DISPLAY_BAUD = 115200,
    // Multijugador SIO: 1 = esta consola es el maestro, 0 = esclavo.
    // Para sintetizar el esclavo se define SIO_ESCLAVO (make ... SIO_ROL=esclavo).
`ifdef SIO_ESCLAVO
    parameter SIO_MAESTRO       = 0
`else
    parameter SIO_MAESTRO       = 1
`endif
) (

    input             clk,
    input             resetn,

    // LEDS
    output wire       LEDS,

    // UART
    input             RXD,
    output            TXD,

    // Hub75
    output            LP_CLK,
    output            LATCH,
    output            NOE,
    output      [4:0] ROW,
    output      [2:0] RGB0,
    output      [2:0] RGB1,

    // SPI flash
    output            spi_clk,
    output            spi_mosi,
    input             spi_miso,
    output            spi_cs_n,

    // NES
    output       nes_latch,
    output       nes_clock,
    input        nes_data,

    // PS2 keyboard
    input        ps2_clk,
    input        ps2_dat,

    // PS2 mouse
    inout        mouse_ps2_clk,
    inout        mouse_ps2_dat,

    // I2C
    inout        i2c_scl,
    inout        i2c_sda,

    // I2S audio (MAX98357A)
    output i2s_bclk,
    output i2s_lrclk,
    output i2s_sd,

    // MAX7219 auxiliary LED matrix
    output MAX7219_DIN,
    output MAX7219_CLK,
    output MAX7219_CS,

    output DISPLAY_TXD,

    // Multijugador SIO (cable hacia la otra consola)
    inout        sio_sc,    // reloj: sale en el maestro, entra en el esclavo
    output       sio_so,    // datos hacia la otra consola
    input        sio_si     // datos desde la otra consola
`ifdef SPIRAM
    // SPI-RAM (4 x APS6404L + SN74HCS138): RAM del procesador
   ,output       spiram_sclk,
    inout  [3:0] spiram_sio,
    output       spiram_ce_n,
    output [1:0] spiram_sel
`endif
);


    wire [31:0] mem_addr;
  reg  [31:0] mem_rdata;
  wire        mem_rstrb;
  wire [31:0] mem_wdata;
  wire [ 3:0] mem_wmask;
  reg  [10:0] cs;
  wire        wr = |mem_wmask;
  wire        rd = mem_rstrb;
  wire [31:0] nes_dout;
  wire nes_interrupt_request;
  wire [31:0] ps2_dout;
  wire ps2_interrupt_request;
  wire [7:0]  nes_botones;   // estado del NES para el multijugador
  wire [7:0]  ps2_botones;   // estado del teclado para el multijugador
  wire [31:0] sio_dout;
  wire        sio_sc_o;
  wire mouse_interrupt_request;
  wire ram_busy;                // la RAM pide espera (SPI-RAM); 0 con BRAM

  // IRQ del CPU: OR de las fuentes de interrupción
  wire cpu_interrupt_request = nes_interrupt_request |
                               ps2_interrupt_request |
                               mouse_interrupt_request;

  // ============== Power-on reset ==============
  // Keep the CPU and peripherals in reset for a few cycles after the FPGA is
  // configured, or after the reset button is released.
  reg [4:0] reset_cnt  = 5'd0;
  reg       cpu_resetn = 1'b0;
  always @(posedge clk) begin
    if (!resetn) begin
      reset_cnt  <= 5'd0;
      cpu_resetn <= 1'b0;
    end else if (reset_cnt != 5'd31) begin
      reset_cnt  <= reset_cnt + 5'd1;
      cpu_resetn <= 1'b0;
    end else begin
      cpu_resetn <= 1'b1;
    end
  end

  // ============== FLASH mapeada en memoria ==============
  // Ventana: 0x0080_0000 - 0x00BF_FFFF (4 MB)
  // word_address = mem_addr[21:2] (palabras de 32 bits)
  // rbusy = 1 mientras la transacción SPI está en curso
  // =====================================================
  localparam [31:0] SPI_FLASH_BASE     = 32'h0080_0000;
  localparam [31:0] FLASH_CODE_OFFSET  = 32'h0002_0000;
  localparam [31:0] FLASH_RESET_ADDR   = SPI_FLASH_BASE + FLASH_CODE_OFFSET;

  wire        flash_sel = (mem_addr[31:22] == SPI_FLASH_BASE[31:22]);
  wire        flash_rstrb = flash_sel & mem_rstrb;
  wire [31:0] flash_rdata;
  wire        flash_rbusy;

  // Flash de arranque: MappedSPIFlash (flash interna de la placa).
  MappedSPIFlash flash (
      .clk(clk),
      .rstrb(flash_rstrb),
      .word_address(mem_addr[21:2]),
      .rdata(flash_rdata),
      .rbusy(flash_rbusy),
      .CLK(spi_clk),
      .CS_N(spi_cs_n),
      .MOSI(spi_mosi),
      .MISO(spi_miso)
  );

  FemtoRV32 #(
      .RESET_ADDR(FLASH_RESET_ADDR)
  ) CPU (
      .clk(clk),
      .reset(cpu_resetn),
      .mem_addr(mem_addr),
      .mem_rdata(mem_rdata),
      .mem_rstrb(mem_rstrb),
      .mem_wdata(mem_wdata),
      .mem_wmask(mem_wmask),
      .mem_rbusy(flash_rbusy | ram_busy),
      .mem_wbusy(ram_busy),
      .interrupt_request(cpu_interrupt_request)
  );

  wire [31:0] uart_display_dout;

  peripheral_uart #(
    .clk_freq(UART_CLK_FREQ),
    .baud(UART_DISPLAY_BAUD),
    .FRACTIONAL_TICK(1)
  ) per_uart_display (
    .clk(clk),
    .rst(!cpu_resetn),
    .d_in(mem_wdata),
    .cs(cs[1]),
    .addr(mem_addr[4:0]),
    .rd(rd),
    .wr(wr),
    .d_out(uart_display_dout),
    .uart_tx(DISPLAY_TXD),
    .uart_rx(1'b1),
    .ledout()
);

  peripheral_nes #(
      .CLK_FREQ(UART_CLK_FREQ)
    ) nes0 (
      .clk(clk),
      .reset(!cpu_resetn),
      .d_in(mem_wdata[15:0]),
      .cs(cs[9]),
      .addr(mem_addr[4:0]),
      .rd(rd),
      .wr(wr),
      .d_out(nes_dout),
      .nes_latch(nes_latch),
      .nes_clock(nes_clock),
      .nes_data(nes_data),
      .interrupt_request(nes_interrupt_request),
      .buttons_out(nes_botones)
    );

  // AV = ciclos de clk por periodo del PS/2 mas lento (10 kHz). Se deriva de
  // la frecuencia real del reloj del SoC (27 MHz Tang Nano -> 2700;
  // 12 MHz iCEBreaker -> 1200) para que el timing PS/2 sea correcto en
  // cualquier placa. REPEAT_CYCLES = AV*3000 (~300 ms): tiempo antes de cada
  // repeticion del auto-repeat por hardware; suficiente para que un toque
  // corto no la alcance (toque = 1 input) y mantener si repita.
  peripheral_ps2 #(
      .AV(UART_CLK_FREQ / 10000),
      .REPEAT_CYCLES((UART_CLK_FREQ / 10000) * 3000)
    ) ps2_0 (
      .clk(clk),
      .reset(!cpu_resetn),
      .d_in(mem_wdata[15:0]),
      .cs(cs[4]),
      .addr(mem_addr[4:0]),
      .rd(rd),
      .wr(wr),
      .d_out(ps2_dout),
      .data_ps2(ps2_dat),
      .clk_ps2(ps2_clk),
      .interrupt_request(ps2_interrupt_request),
      .buttons_out(ps2_botones)
    );

  wire [31:0] i2c_dout;
  perip_i2c i2c_0 (
      .clk(clk), .reset(!cpu_resetn), .cs(cs[3]),
      .addr(mem_addr[15:0]), .d_in(mem_wdata), .wmask(mem_wmask),
      .rd(rd), .wr(wr), .d_out(i2c_dout), .scl(i2c_scl), .sda(i2c_sda)
  );

  // I2S audio (Equipo I). Mapeado en 0x0046 (cs[6]).
  wire [31:0] i2s_dout;
  perip_i2s #(
      .FCIA_FPGA(UART_CLK_FREQ),
      .FS_AUDIO(44100)
    ) i2s_0 (
      .clk(clk),
      .rst(!cpu_resetn),
      .d_in(mem_wdata),
      .cs(cs[6]),
      .addr(mem_addr[3:0]),
      .rd(rd),
      .wr(wr),
      .d_out(i2s_dout),
      .i2s_bclk(i2s_bclk),
      .i2s_lrclk(i2s_lrclk),
      .i2s_sd(i2s_sd)
    );

  // PS/2 mouse (0x0044): DONE queda pendiente hasta leer OUT.
  wire [31:0] mouse_dout;
  peripheral_ps2_mouse_mmio #(
      .CLK_MHZ(UART_CLK_FREQ / 1000000)
  ) mouse0 (
      .clk(clk),
      .reset(!cpu_resetn),
      .cs(cs[7]),
      .rd(rd),
      .wr(wr),
      .addr(mem_addr[4:0]),
      .d_in(mem_wdata),
      .wmask(mem_wmask),
      .d_out(mouse_dout),
      .done(),
      .interrupt_request(mouse_interrupt_request),
      .data_ps2(mouse_ps2_dat),
      .clk_ps2(mouse_ps2_clk)
  );

  // MAX7219 auxiliary LED matrix (0x004A0000)
  wire [31:0] max7219_dout;

  peripheral_max7219 #(
      .TICK_CYCLES(10)
  ) max7219 (
      .clk(clk),
      .reset(!cpu_resetn),
      .d_in(mem_wdata),
      .cs(cs[10]),
      .addr(mem_addr[4:0]),
      // STATUS must remain valid during CPU load completion.
      .rd(1'b1),
      .wr(&mem_wmask),
      .d_out(max7219_dout),
      .SDOUT(MAX7219_DIN),
      .SCLK(MAX7219_CLK),
      .CS(MAX7219_CS)
  );

  wire [31:0] RAM_rdata;
  wire [14:0] ram_word_address = mem_addr[16:2];

`ifdef SPIRAM
  // ============== SPI-RAM como RAM ==============
  // Ocupa la ventana por defecto (cs[0]): todo lo que no es flash ni
  // periférico. La CPU direcciona 24 bits y el bit 23 elige la flash, así que
  // la RAM queda en la memoria 0 (8 MB); el código usa 0x000000-0x3FFFFF, por
  // debajo de la UART. Cada acceso tarda una trama QPI (~2-3 us) y la CPU
  // espera con ram_busy (mem_rbusy / mem_wbusy). Ver cores/spiram/spiram_mem.v.
  spiram_mem RAM (
      .clk   (clk),
      .reset (!cpu_resetn),
      .sel   (cs[0]),
      .addr  (mem_addr[24:0]),
      .rstrb (mem_rstrb),
      .wmask (mem_wmask),
      .wdata (mem_wdata),
      .rdata (RAM_rdata),
      .busy  (ram_busy),
      .sclk_o(spiram_sclk),
      .sio_io(spiram_sio),
      .ce_n_o(spiram_ce_n),
      .sel_o (spiram_sel)
  );
`else
  assign ram_busy = 1'b0;       // la BRAM responde en un ciclo

  bram #(
      .ADDR_WIDTH(11),
  ) RAM (
      .clk  (clk),
      .wen  ({4{cs[0]}} & mem_wmask),
      .addr (ram_word_address),
      .wdata(mem_wdata),
      .rdata(RAM_rdata)
  );
`endif

  wire [31:0] uart_dout;

  peripheral_uart #(
      .clk_freq(UART_CLK_FREQ),
      .baud(UART_BAUD)
  ) per_uart (
      .clk(clk),
      .rst(!cpu_resetn),
      .d_in(mem_wdata),
      .cs(cs[5]),
      .addr(mem_addr[4:0]),
      .rd(rd),
      .wr(wr),
      .d_out(uart_dout),
      .uart_tx(TXD),
      .uart_rx(RXD),
      .ledout(LEDS)
  );

  hub75 #(
      .COLOR_BITS(4)
  ) hub75_display (
      .clk(clk),
      .rst(!cpu_resetn),
      .sel_hub75(cs[8]),
      .wstrb(wr),
      .wdata(mem_wdata),
      .r0(RGB0[0]),
      .g0(RGB0[1]),
      .b0(RGB0[2]),
      .r1(RGB1[0]),
      .g1(RGB1[1]),
      .b1(RGB1[2]),
      .addr(ROW),
      .clk_out(LP_CLK),
      .latch(LATCH),
      .oe(NOE)
  );


  // ============== Multijugador SIO ==============
  // Manda solo el estado del NES y del teclado a la otra consola por 3 pines
  // y deja el de la otra en 0x004B0010 (NES) y 0x004B0014 (teclado).
  // El maestro genera SC (100 kHz); en el esclavo el pin SC queda como entrada.
  perip_sio #(
      .IS_MASTER(SIO_MAESTRO),
`ifdef ICE_BREAKER
      .CLK_HZ(12000000)
`else
      .CLK_HZ(UART_CLK_FREQ)
`endif
    ) sio0 (
      .clk(clk),
      .reset(!cpu_resetn),
      .d_in(mem_wdata),
      .cs(cs[2]),
      .addr(mem_addr[4:0]),
      .rd(rd),
      .wr(wr),
      .d_out(sio_dout),
      .nes_local(nes_botones),
      .ps2_local(ps2_botones),
      .sc_o(sio_sc_o),
      .sc_i(sio_sc),
      .so(sio_so),
      .si(sio_si)
    );

  assign sio_sc = SIO_MAESTRO ? sio_sc_o : 1'bz;

  // ============== Decodificador de direcciones ==============
  always @* begin
    if (flash_sel) cs = 11'b00000000000;
    else
      case (mem_addr[31:16])
        16'h0040: cs = 11'b00000100000; // UART        (cs[5])
        16'h0044: cs = 11'b00010000000; // PS/2 mouse  (cs[7])
        16'h0045: cs = 11'b00000001000; // I2C         (cs[3])
        16'h0046: cs = 11'b00001000000; // I2S         (cs[6])
        16'h0047: cs = 11'b00100000000; // HUB75       (cs[8])
        16'h0048: cs = 11'b00000010000; // PS2 teclado (cs[4])
        16'h0041: cs = 11'b00000000010; // UART pantallas (cs[1])
        16'h0049: cs=  11'b01000000000; // NES         (cs[9])
        16'h004A: cs = 11'b10000000000; // MAX7219 (cs[10])
        16'h004B: cs = 11'b00000000100; // SIO multijugador (cs[2])
        default:  cs = 11'b00000000001; // RAM         (cs[0])
      endcase
  end

  // ============== MUX de lecturas hacia el RV32 ==============
  always @* begin
  if (flash_sel) mem_rdata = flash_rdata;
  else case (cs)
      11'b00000100000: mem_rdata = uart_dout;   // UART
      11'b00000001000: mem_rdata = i2c_dout;    // I2C
      11'b00001000000: mem_rdata = i2s_dout;    // I2S
      11'b00010000000: mem_rdata = mouse_dout;  // PS/2 mouse
      11'b00000010000: mem_rdata = ps2_dout;    // PS2 teclado
      11'b01000000000: mem_rdata = nes_dout;    // NES
      11'b00000000010: mem_rdata = uart_display_dout;
      11'b10000000000: mem_rdata = max7219_dout;
      11'b00000000100: mem_rdata = sio_dout;    // SIO multijugador
      default:       mem_rdata = RAM_rdata;
    endcase
  end

`ifdef BENCH
  always @(posedge clk) begin
    if (cs[5] & wr) begin
      $write("%c", mem_wdata[7:0]);
      $fflush(32'h8000_0001);
    end
  end
`endif

endmodule