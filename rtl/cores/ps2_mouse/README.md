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

The firmware maps X/Y movement to arrow keys and left/right clicks to A/B.
Wheel events remain available in the event byte but are not assigned a key.
These are relative movement/button events, not absolute pointer coordinates.

## Tang Nano 9K wiring

The CST assigns PS/2 clock to FPGA package pin 37 and data to pin 39. Both are
open-drain PS/2 signals and use pull-ups. These pads are also connected to the
microSD socket, so remove the microSD card while using the mouse. Keep a common
ground and do not apply 5 V logic directly to FPGA pins.

The SoC build adds the generated RTL and MMIO wrapper through `rtl/Makefile`.
Build and programming commands are defined by the Tang Nano 9K board targets;
do not use the removed standalone mouse test/programming targets.

## Protocol limitations

Initialization consumes the expected BAT/ID responses but does not validate
their values. The receiver has no timeout, retry, packet FIFO, or recovery for
malformed frames. It expects four-byte Stream Mode packets after setup; a
mouse that does not respond as expected can remain waiting until reset.
