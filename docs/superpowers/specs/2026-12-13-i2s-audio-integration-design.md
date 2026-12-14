# I2S Audio Integration Design (Equipo I)

## Context and problem

`perip_i2s` (Equipo I) is already instantiated in `SOC.v` at `0x00460000`
(`cs[6]`) with `FCIA_FPGA = 27 MHz`, and its pins are assigned in
`kubix_tang_nano_9k.cst` (BCLK 68, LRCLK 69, DIN 70). The firmware side was
reduced on 12-12 to a single-voice `hal_sonido` with sounds as C arrays, but
nothing in the console played sound yet:

- The menu firmware did not call `sonido_iniciar()` or `audio_servicio()`.
- `sonidos.c` held only a 440 Hz test tone generated for 17 219 Hz
  (DIV = 49), so at DIV = 53 it played about 7.5 % flat.
- `audio_servicio()` wrote silence (`0x80`) into the FIFO whenever nothing was
  playing. The code runs from SPI flash (about 66 cycles per 32-bit fetch),
  so this cost CPU time even when the console was silent.
- `i2s.h` repeated the base address instead of using
  `HardwareConfig_bits.h`.

## Hardware and RTL

- No RTL change. `perip_i2s` keeps its register map:
  - `+0x0` CONTROL: `[0]` EN, `[1]` FLUSH (pulse), `[2]` CLR_ERR (pulse).
  - `+0x4` STATUS: `[10:0]` LEVEL, `[16]` EMPTY, `[17]` FULL,
    `[18]` UNDERFLOW, `[19]` OVERFLOW, `[20]` RUN.
  - `+0x8` DATA: `[7:0]` u8 sample (128 = silence).
  - `+0xC` CLKDIV: `[15:0]` DIV, `Fs = 27 MHz / (32 * DIV)`.
- With the FIFO empty the peripheral transmits silence and sets UNDERFLOW
  (`perip_i2s.v`, `muestra = empty ? 0 : ...`; RTL test A5). LRCLK and BCLK
  never stop while EN = 1, so the MAX98357A stays locked between sounds.
- `DIV = 53` gives `Fs = 15 919.8 Hz`, inside the 16 kHz LRCLK range of the
  MAX98357A. DIV = 49 (17 219 Hz) is outside every supported range.
- Add `rtl/bench_audio.v` and `make sim_audio`: the real `SOC.v`, the SPI flash
  model from `bench_quark_flash.v`, an I2S receiver and a UART receiver, running
  `firmware/PROGRAMS/audio_test.c` from flash.

## Firmware behavior

- `HardwareConfig_bits.h` gets the I2S offsets; `i2s.h` builds its register
  macros from `I2S_BASE` and those offsets.
- `hal_sonido` keeps the single-voice API (`sonido_iniciar`,
  `sonido_reproducir`, `sonido_parar`, `sonido_sonando`, `audio_servicio`) and
  adds `sonido_huecos()`:
  - `audio_servicio()` returns at once when nothing is playing.
  - It fills the FIFO up to `SONIDO_NIVEL = 1020` samples (64 ms ahead), reads
    the flash four samples at a time (arrays are 4-byte aligned), and runs from
    RAM (`.fastcode`, copied by `crt0_spiflash.S`).
  - `sonido_reproducir()` flushes the FIFO so a new effect replaces the old
    one immediately, then pre-fills.
  - If STATUS.UNDERFLOW is set while samples are still pending, it counts a gap
    and clears the flag.
- `include/i2s/efectos.c` maps console events to sounds. `main.c` includes it
  after the games and calls it from five places (key handler, game start,
  after each tick, pause, game over). It reads counters the games already
  keep (scores, `rally_hits`, Tetris `eventos`), so no game file changes.
- `main.c` calls `sonido_iniciar()` at boot and `audio_servicio()` twice per
  loop iteration.

## Sounds

- `firmware/PROGRAMS/ASSETS/SONIDOS/sonidos.txt` lists every sound (source
  WAV, trim, peak). Six come from the Equipo I WAVs; the rest are generated
  by `firmware/TOOLS/sfx_tonos.py` (square waves and LFSR noise) and are not
  versioned.
- `make sonidos` (in `firmware/PROGRAMS`) runs `sfx_tonos.py` and
  `wav2sonidos.py`, which resamples with a Kaiser-windowed sinc to
  `27 MHz / (32 * 53)`, normalizes, quantizes to u8 and writes
  `include/i2s/sonidos.c` and `sonidos.h` (with the `SONAR(name)` macro).

## Validation

Measured in `make sim_audio` (real `SOC.v`, code in flash, 27 MHz):

| | Previous `hal_sonido` | This design |
|---|---:|---:|
| Cycles per sample, silence | 208 | 0 (returns at once) |
| Cycles per sample, playing | 614 | 39 |
| CPU share while playing at 15 919.8 Hz | 36 % | 2.3 % |


- Build the menu firmware and `audio_test.c` with the RISC-V toolchain.
- `make sim_audio`: `audio_test.c` must print `audio_test: PASA`, the I2S
  frames must be well formed at 15 919.8 Hz and `SONIDO_beep` must come out
  of the pins sample by sample.
- Synthesize and place the Tang Nano 9K SoC: it must close timing at 27 MHz.
- Physical validation (hearing the effects, measuring LRCLK) remains a user
  action on the board.

## Limitations

One voice: an effect cuts the previous one. There is no background music.
The FIFO covers 64 ms; a single loop iteration that takes longer (for example
a full-screen redraw from flash) leaves a gap, which `sonido_huecos()` counts.
An I2S "FIFO low" interrupt would remove that limit but needs an RTL change.
