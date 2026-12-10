`timescale 1ns / 1ps
module SOC #(
    parameter UART_CLK_FREQ = 27000000,
    parameter UART_BAUD     = 57600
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
    
    // I2C EEPROM
    inout  wire  sda,
    inout  wire  scl
);

  wire [31:0] mem_addr;
  reg  [31:0] mem_rdata;
  wire        mem_rstrb;
  wire [31:0] mem_wdata;
  wire [ 3:0] mem_wmask;
  reg  [ 9:0] cs;
  wire [31:0] nes_dout;
  wire nes_interrupt_request;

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
      .mem_rbusy(flash_rbusy),
      .mem_wbusy(1'b0),
      .interrupt_request(nes_interrupt_request)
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
      .interrupt_request(nes_interrupt_request)
    );

  wire [31:0] RAM_rdata;
  wire [14:0] ram_word_address = mem_addr[16:2];
  wire        wr = |mem_wmask;
  wire        rd = mem_rstrb;

`ifdef ICE_BREAKER
  ice40up5k_spram RAM (
      .clk  (clk),
      .wen  ({4{cs[0]}} & mem_wmask),
      .addr (ram_word_address),
      .wdata(mem_wdata),
      .rdata(RAM_rdata)
  );
`else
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
`ifdef ICE_BREAKER
      .clk_freq(12000000),
`else
      .clk_freq(UART_CLK_FREQ),
`endif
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
    wire [31:0] i2c_dout;

  perip_i2c i2c_0 (
      .clk   (clk),
      .reset (!cpu_resetn),
      .cs    (cs[7]),
      .addr  (mem_addr[15:0]),
      .d_in  (mem_wdata),
      .rd    (rd),
      .wr    (wr),
      .wmask (mem_wmask),
      .d_out (i2c_dout),
      .sda   (sda),
      .scl   (scl)
  );

  // ============== Decodificador de direcciones ==============
  always @* begin
    if (flash_sel) cs = 10'b0000000000;
    else
      case (mem_addr[31:16])
        16'h0040: cs = 10'b0000100000; // UART
        16'h0046: cs = 10'b0010000000; // I2C EEPROM
        16'h0047: cs = 10'b0100000000; // HUB75
        16'h0049: cs=  10'b1000000000; // NES
        default:  cs = 10'b0000000001; // RAM
      endcase
  end

  // ============== MUX de lecturas hacia el RV32 ==============
  always @* begin
  if (flash_sel) mem_rdata = flash_rdata;
  else case (cs)
      10'b0000100000: mem_rdata = uart_dout;
      10'b0010000000: mem_rdata = i2c_dout;
      10'b1000000000: mem_rdata = nes_dout;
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
