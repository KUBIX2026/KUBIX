/* Constants for memory-mapped IO registers.                      */
/* Decoder address scheme - each device gets 64KB aligned base address */

// Device base addresses (matching RTL SOC.v mem_addr[31:16] decoder)
#define UART_BASE     0x0040000
#define UART_SCREEN   0x00410000
#define I2S_BASE      0x00460000
#define HUB75_BASE    0x00470000
#define I2C_BASE      0x00450000
#define PS2_BASE      0x00480000
#define NES_BASE      0x00490000
#define SIO_BASE      0x004B0000
#define PS2_MOUSE_BASE 0x00440000

// UART register offsets (matching peripheral_uart.v addr[4:0])
#define UART_DATA_OFFSET  0x08
#define UART_CTRL_OFFSET  0x10
#define UART_TX_WR_BIT    0
#define UART_RX_ACK_BIT   1
#define UART_LEDOUT_BIT   2
#define UART_TX_WR        (1 << UART_TX_WR_BIT)
#define UART_RX_ACK       (1 << UART_RX_ACK_BIT)
#define UART_LEDOUT       (1 << UART_LEDOUT_BIT)
#define UART_RX_ERROR_BIT 7
#define UART_RX_AVAIL_BIT 8
#define UART_TX_BUSY_BIT  9
#define UART_RX_ERROR     (1 << UART_RX_ERROR_BIT)
#define UART_RX_AVAIL     (1 << UART_RX_AVAIL_BIT)
#define UART_TX_BUSY      (1 << UART_TX_BUSY_BIT)

// HW_CONFIG register offsets
#define HW_CONFIG_RAM_OFFSET      0x00
#define HW_CONFIG_DEVICES_OFFSET  0x04
#define HW_CONFIG_CPUINFO_OFFSET  0x08

// PS2 register offsets (matching perip_ps2.v addr[4:0])
#define PS2_DATA_OFFSET   0x10   // out_RX: estado de botones [7:0] (A,B,Select,Start,Up,Down,Left,Right)
#define PS2_DONE_OFFSET   0x14   // done: flag de trama completa (bit 0)

// NES register offset (matching perip_nes.v addr[4:0])
#define NES_DATA_OFFSET   0x10   // buttons_q: estado de botones [7:0]

// SIO multijugador (matching perip_sio.v addr[4:0])
#define SIO_CTRL_OFFSET    0x00   // W: [2] CLR_ERR
#define SIO_STATUS_OFFSET  0x04   // R: [0] BUSY, [3] FRAME_ERR, [4] TIMEOUT, [5] MASTER, [6] ENLACE
#define SIO_NES_OFFSET     0x10   // R: botones del NES de la otra consola [7:0]
#define SIO_PS2_OFFSET     0x14   // R: botones del teclado de la otra consola [7:0]

// I2C register offsets (matching peripheral_i2c.v)
#define I2C_CTRL_OFFSET       0x00
#define I2C_STATUS_OFFSET     0x04
#define I2C_DATA_OFFSET       0x08
#define I2C_PRESCALER_OFFSET  0x0C

// I2S register offsets (matching perip_i2s.v addr[3:0]; Equipo I)
#define I2S_CONTROL_OFFSET 0x00   // R/W: [0] EN, [1] FLUSH (pulso), [2] CLR_ERR (pulso)
#define I2S_STATUS_OFFSET  0x04   // R: [10:0] LEVEL, [16] EMPTY, [17] FULL, [18] UNDERFLOW, [19] OVERFLOW, [20] RUN
#define I2S_DATA_OFFSET    0x08   // W: [7:0] muestra u8 (128 = silencio)
#define I2S_CLKDIV_OFFSET  0x0C   // R/W: [15:0] DIV, Fs = clk / (32 * DIV); se escribe con RUN = 0

// MAPPED SPI FLASH base address
#define MAPPED_SPI_FLASH_BASE 0x00800000

// Full register addresses (base + offset)
#define UART_DATA      (UART_BASE + UART_DATA_OFFSET)
#define UART_CTRL      (UART_BASE + UART_CTRL_OFFSET)
#define UART_SCREEN_DATA (UART_SCREEN + UART_DATA_OFFSET)
#define UART_SCREEN_CTRL (UART_SCREEN + UART_CTRL_OFFSET)
#define HUB75_CTRL     (HUB75_BASE + 0x00)
#define PS2_CTRL       (PS2_BASE + 0x00)
#define PS2_DATA       (PS2_BASE + PS2_DATA_OFFSET)
#define PS2_DONE       (PS2_BASE + PS2_DONE_OFFSET)
#define NES_DATA       (NES_BASE + NES_DATA_OFFSET)
#define SIO_CTRL       (SIO_BASE + SIO_CTRL_OFFSET)
#define SIO_STATUS     (SIO_BASE + SIO_STATUS_OFFSET)
#define SIO_NES        (SIO_BASE + SIO_NES_OFFSET)
#define SIO_PS2        (SIO_BASE + SIO_PS2_OFFSET)
#define I2C_CTRL       (I2C_BASE + I2C_CTRL_OFFSET)
#define I2C_STATUS     (I2C_BASE + I2C_STATUS_OFFSET)
#define I2C_DATA       (I2C_BASE + I2C_DATA_OFFSET)
#define I2C_PRESCALER  (I2C_BASE + I2C_PRESCALER_OFFSET)
#define PS2_MOUSE_INIT    (PS2_MOUSE_BASE + 0x0C)
#define PS2_MOUSE_DATA    (PS2_MOUSE_BASE + 0x10) // Reading acknowledges the pending event
#define PS2_MOUSE_DONE    (PS2_MOUSE_BASE + 0x14) // Sticky interrupt-pending status
#define PS2_MOUSE_PACKETS (PS2_MOUSE_BASE + 0x18)

#define HW_CONFIG_RAM      (0x004D0000 + HW_CONFIG_RAM_OFFSET)
#define HW_CONFIG_DEVICES  (0x004D0000 + HW_CONFIG_DEVICES_OFFSET)
#define HW_CONFIG_CPUINFO  (0x004D0000 + HW_CONFIG_CPUINFO_OFFSET)


// // I want to delete this but I'm not brave enough to fix everything later xd
// /* Backward compatibility aliases for old one-hot based code */
// #define IO_UART_DAT      UART_DATA
// #define IO_UART_CNTL     UART_CTRL
// #define IO_HW_CONFIG_RAM      HW_CONFIG_RAM
// #define IO_HW_CONFIG_DEVICES  HW_CONFIG_DEVICES
// #define IO_HW_CONFIG_CPUINFO  HW_CONFIG_CPUINFO
// #define IO_MAPPED_SPI_FLASH   MAPPED_SPI_FLASH_BASE
//
// /* Bit position constants (for code that checks specific bits) */
// #define IO_UART_DAT_bit      1
// #define IO_UART_CNTL_bit     2
// #define IO_HW_CONFIG_RAM_bit      17
// #define IO_HW_CONFIG_DEVICES_bit  18
// #define IO_HW_CONFIG_CPUINFO_bit  19
// #define IO_MAPPED_SPI_FLASH_bit   20
