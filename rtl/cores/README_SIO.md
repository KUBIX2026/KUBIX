# Periférico multijugador SIO (perip_sio) — una FPGA por pantalla

Grupo MultijugadorRed. Código fuente, testbenches de cada módulo y documentación del protocolo: https://github.com/KUBIX2026/MultijugadorRed

Enlace serial síncrono entre **dos consolas KUBIX** (una pareja de pantallas). Una es el maestro y la otra el esclavo. En cada intercambio las dos se mandan al mismo tiempo una trama de 32 bits, `0xAA | CMD | DATO1 | DATO2`, MSB primero, con SC a 100 kHz (unos 0,36 ms por trama). La cabecera `0xAA` la pone el hardware.

Base `0x004B0000`, `cs[2]` (`0x004A0000` / `cs[1]` lo usa rxtx_flash, PR #2; `cs[7]` lo usa I2C, PR #1). En `rtl/SOC.v`: parámetro `SIO_MAESTRO`, puertos `sio_sc`, `sio_so` y `sio_si`, instancia `sio0`, decodificador `16'h004B` y entrada `sio_dout` en el mux. No usa interrupción.

| Registro | Offset | Dirección | Bits | Permiso | Reset | Efecto |
|---|---:|---:|---|---|---|---|
| CTRL | 0x00 | 0x004B0000 | [0] START, [1] ACK_RX, [2] CLR_ERR | W | 0 | Pulsos. START solo en el maestro y se ignora si BUSY = 1. ACK_RX baja RX_PENDING y OVERRUN. CLR_ERR baja FRAME_ERR y TIMEOUT. Se lee 0 |
| STATUS | 0x04 | 0x004B0004 | [0] BUSY, [1] RX_PENDING, [2] OVERRUN, [3] FRAME_ERR, [4] TIMEOUT, [5] MASTER | R | MASTER | Leer no borra nada |
| TX_DATA | 0x08 | 0x004B0008 | [23:16] CMD, [15:8] DATO1, [7:0] DATO2 | R/W | 0 | Trama del próximo intercambio. En el esclavo es la respuesta |
| RX_DATA | 0x0C | 0x004B000C | [31:24] 0xAA, [23:16] CMD, [15:8] DATO1, [7:0] DATO2 | R | 0 | Última trama válida. Una trama con cabecera o comando inválido se descarta y activa FRAME_ERR |

- Solo se decodifica `mem_addr[3:0]`: 0x10–0x1C repiten 0x00–0x0C.
- Lectura registrada, igual que `perip_ps2.v`.
- `make sim_sio` funciona con Icarus Verilog 12 y 13. Para Icarus 13 se movieron antes de su primer uso las declaraciones de `wr`/`rd` en `SOC.v` y de `instr`, `funct3IsShift`, `writeBackData` y `LOAD_*` en el CPU (solo declaraciones; la lógica no cambia).
- El maestro ve el estado del esclavo con un intercambio de retraso, porque el esclavo responde con lo que tenía cargado en TX_DATA.
- Comandos: `0x01` jugador maestro, `0x02` jugador esclavo, `0x03` pelota, `0xF0` evento, `0xF1` handshake.

## Rol de cada consola

El rol se escoge al sintetizar y el firmware lo lee en `STATUS.MASTER`, así que el mismo programa sirve en las dos consolas.

```bash
cd rtl
make ICEBREAKER.synth                    # consola maestro (por defecto)
make ICEBREAKER.synth SIO_ROL=esclavo    # consola esclavo
```

En el maestro `sio_sc` es salida; en el esclavo es entrada (alta impedancia).

## Cuatro pantallas: dos parejas

Cada FPGA tiene un solo `perip_sio`. Con cuatro pantallas quedan dos parejas fijas, cada una con su propio cable, que no comparten ningún hilo:

| FPGA | Rol | Síntesis | Cable |
|---|---|---|---|
| Pantalla 1 | maestro | `make ICEBREAKER.synth` | A, con la pantalla 2 |
| Pantalla 2 | esclavo | `make ICEBREAKER.synth SIO_ROL=esclavo` | A, con la pantalla 1 |
| Pantalla 3 | maestro | `make ICEBREAKER.synth` | B, con la pantalla 4 |
| Pantalla 4 | esclavo | `make ICEBREAKER.synth SIO_ROL=esclavo` | B, con la pantalla 3 |

Las pantallas 1 y 3 usan el mismo bitstream, y las 2 y 4 también. El firmware es el mismo en las cuatro.

## Cable entre consolas

| Señal | iCEBreaker (PMOD2) | Tang Primer 25K (PMOD) | Conexión |
|---|---|---|---|
| `sio_sc` | 21 (P2_3) | G11 | SC maestro → SC esclavo |
| `sio_so` | 23 (P2_8) | G10 | SO de una → SI de la otra |
| `sio_si` | 20 (P2_9) | D11 | SI de una ← SO de la otra |
| GND | GND | GND | GND ↔ GND |

`sio_sc` y `sio_si` tienen pull-up: con el cable suelto llega `0xFF` en la cabecera y salta FRAME_ERR. En la iCEBreaker esos pines son del PMOD2, el mismo de NES y PS/2; no se puede tener puesta la placa de LEDs y botones del PMOD2.

## Firmware

- Direcciones: `firmware/LIBFEMTORV32/HardwareConfig_bits.h` (`SIO_BASE` y offsets).
- API: `firmware/PROGRAMS/include/sio.h` y `firmware/PROGRAMS/sio.c`. Se incluye con `#include "sio.c"`.
  - `sio_init()`, `sio_es_maestro()`, `sio_cargar(cmd, d1, d2)`, `sio_intercambio()`, `sio_recibir(&t)`, `sio_handshake(intentos)`, `sio_estado()`, `sio_borrar_errores()`.
- Uso en el juego, una vez por frame: el maestro carga su estado, llama `sio_intercambio()` y lee la respuesta con `sio_recibir()`; el esclavo solo mantiene `sio_cargar()` al día y lee con `sio_recibir()`.

## Prueba

`firmware/PROGRAMS/sio_test.c`: el esclavo responde cada trama con DATO1 + 1; el maestro hace el handshake, manda 6 tramas y revisa las respuestas. Se repite cada 2 s.

```bash
cd firmware/PROGRAMS
make sio_test.spiflash.bin BOARD=icebreaker
cd ../../rtl
make sim_sio            # simula dos consolas completas unidas por el cable
```

`make sim_sio` (`rtl/bench_sio.v`) arma dos SoC completos, el maestro a 12 MHz y el esclavo a 12,006 MHz, cada uno con su flash (modelo del comando 0x03) y su UART. Resultado esperado:

```
[M] SIO maestro
[E] SIO esclavo listo
[M] handshake: OK
[M] envio 01 10 55 | recibo F1 FF EE (handshake anterior): OK
[M] envio 01 11 55 | recibo 02 11 55: OK
...
[M] fallas: 00
[M] FIN
```

En las placas: grabar `sio_test` en la flash de las dos consolas (`make sio_test.prog BOARD=icebreaker`), cargar el bitstream de maestro en una y el de esclavo en la otra, conectar el cable y abrir la UART de cada una a 57600. Si se desconecta el cable, el maestro muestra `handshake: sin respuesta, revisar cables`.

## Recursos (iCEBreaker, 12 MHz)

| | LC | RAM | IO | Fmax |
|---|---|---|---|---|
| SoC sin SIO | 2133 / 5280 | 28 / 30 | 28 / 39 | 20,2 MHz |
| SoC maestro | 2410 / 5280 | 28 / 30 | 31 / 39 | 20,7 MHz |
| SoC esclavo | 2459 / 5280 | 28 / 30 | 31 / 39 | 20,5 MHz |
