# PS/2 Mouse SoC Integration Design

## Context and problem

The SoC reserves `0x00440000` for the PS/2 mouse, but `SOC.v` currently returns
zero there, does not instantiate the mouse wrapper, and does not include mouse
events in the CPU interrupt request. Firmware has polling helpers, but the
mouse's `DONE` signal lasts only 30 system-clock cycles, so polling can miss an
event.

The existing mouse core produces one byte of event flags per completed packet.
It does not provide absolute coordinates or a packet FIFO.

## Hardware and RTL

- Preserve the existing `0x0044` address decode and register map:
  - `+0x0C`: initialize the mouse.
  - `+0x10`: last completed `OUT` byte.
  - `+0x14`: pending mouse interrupt status.
  - `+0x18`: completed-packet counter.
- Instantiate `peripheral_ps2_mouse_mmio` in `SOC.v`. Include its wrapper and
  generated/namespaced core RTL in the SoC source list using the existing
  `prepare_soc_sources.py` flow.
- Add bidirectional mouse PS/2 clock and data ports to the SoC. Assign FPGA
  package pins 37 and 39 in the Tang Nano 9K CST. These pads connect to the
  microSD socket; the microSD card must remain disconnected while the mouse is
  used. Preserve all other pin assignments, including I2C.
- In the MMIO wrapper, latch an interrupt-pending bit on the rising edge of
  `DONE`. Hold it until the CPU reads `OUT` at `+0x10`. If a new packet arrives
  on the same cycle as that read, the new event takes priority and remains
  pending. The status register at `+0x14` reports this pending bit.
- Add the wrapper's pending interrupt request to the existing CPU interrupt
  OR. This converts the short `DONE` pulse into a level the CPU can reliably
  observe and acknowledge.

## Firmware behavior

- Keep the existing vector setup and initialize the mouse through `+0x0C`
  before enabling global interrupts.
- In the existing ISR, check the mouse pending status at `+0x14`; only when it
  is set, read the event byte at `+0x10`. This read acknowledges the event.
- Convert event flags into the existing global key queue:
  - X positive/negative -> right/left.
  - Y positive/negative -> up/down.
  - Left/right click -> A/B, enqueued only on a press transition.
  - Wheel flags remain readable but do not generate keys.
- Do not change NES or keyboard handling. The existing queue remains the
  overflow boundary, and `key_push` continues to discard new keys when full.

## Cleanup and documentation

There are no mouse testbench source files under `rtl/cores/ps2_mouse`; its
`PRUEBAS/` references are stale. Remove the broken standalone test/simulation
targets and obsolete testbench-only documentation references from the
mouse-local Makefile and README. Retain the mouse RTL, MMIO wrapper, source
preparation script, protocol notes, and SoC integration documentation. Do not
add or retain a mouse testbench as part of this cleanup.

## Validation

- Build the firmware and verify the existing interrupt handler still compiles.
- Elaborate and synthesize the Tang Nano 9K SoC with the mouse sources included.
- Do not program the FPGA; physical validation remains a separate user action.

## Limitations

The core retains only the latest packet, not a FIFO. Multiple packets arriving
before firmware reads `OUT` can coalesce, and a full firmware key queue drops
new actions. This integration does not add protocol timeouts, retries, or
absolute pointer support.
