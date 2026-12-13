# PS/2 mouse SoC peripheral

The PS/2 mouse core is integrated into the Tang Nano 9K SoC at base address
`0x00440000`. The RTL in `TOP/` implements host initialization and Stream Mode
packet reception. `peripheral_ps2_mouse.v` provides the persistent packet
registers, while `peripheral_ps2_mouse_mmio.v` adds the initialization
register and interrupt-pending handshake. `prepare_soc_sources.py` namespaces
the generic modules before the main SoC build.

## MMIO registers

| Address | Access | Description |
|---|---|---|
| `0x0044000C` | write | Write bit 0 as 1 to start mouse initialization. |
| `0x00440010` | read | Last completed event byte. Reading acknowledges a pending interrupt. |
| `0x00440014` | read | Bit 0 is the sticky interrupt-pending status. |
| `0x00440018` | read | Number of completed packets. |

An event sets the pending status and raises the SoC interrupt request. The
status remains set until firmware reads `OUT`. The core stores only the latest
packet; there is no FIFO, so events may coalesce if firmware does not service
them promptly.

## Event byte

| Bit | Meaning |
|---|---|
| 7 | X positive |
| 6 | X negative |
| 5 | Y negative |
| 4 | Y positive |
| 3 | Wheel positive |
| 2 | Wheel negative |
| 1 | Right click |
| 0 | Left click |

Each packet reports relative movement and the state of the left and right
buttons. The SoC reports a direction for any nonzero X or Y displacement.
Set `UMBRAL_XY` on `peripheral_ps2_mouse_mmio` to require a larger displacement
per packet.

## Tang Nano 9K wiring

The [CST](../../boards/gowin/kubix_tang_nano_9k.cst) assigns PS/2 clock to
FPGA package pin **31** and data to pin **32**, both on the side header.
Use a common ground and open-drain lines with pull-ups to 3.3 V on the FPGA
side. Use bidirectional level shifting if the mouse side pulls either line
to 5 V. [Sipeed board schematic](https://uelectronics.com/wp-content/uploads/2024/11/Tang_Nano_9k_3672_Schematic.pdf)

Run `make -C rtl sim_ps2_mouse` from the repository root to exercise the
PS/2 bus, event registers and interrupt with Icarus Verilog. The Tang Nano 9K
bitstream is built with `make -C rtl compsoc`.

## Protocol limitations

Initialization checks ACK, BAT, device ID and frame parity. Stream Mode uses
three-byte packets for ID `0x00` and four-byte packets for ID `0x03`. The
controller restarts on invalid frames and on a timeout during initialization
or after the first byte of a packet. The event registers hold one packet.
