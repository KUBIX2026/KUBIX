# Periférico multijugador SIO (perip_sio): una FPGA por pantalla

Grupo MultijugadorRed. El código de cada módulo con sus testbenches y la documentación del protocolo están en https://github.com/KUBIX2026/MultijugadorRed

## Qué hace

Une **dos consolas KUBIX** con un cable de 3 hilos más GND. Cada consola le manda a la otra, sola y sin que el programa haga nada, el estado de su **control NES** y de su **teclado PS/2**. Lo que llega de la otra consola queda en dos registros que el juego lee igual que los locales.

- Una consola es el maestro y la otra el esclavo. El maestro genera el reloj SC a 100 kHz.
- El maestro arranca un intercambio cada 1 ms. En ese intercambio las dos consolas se mandan una trama de 32 bits al mismo tiempo (full duplex). Cada trama dura unos 0,36 ms.
- La trama es `0xAA | 0x01 | NES | PS2`, con el MSB primero. NES y PS2 usan el mismo formato de botones que `perip_nes` y `perip_ps2`: bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right (1 = presionado).
- El esclavo responde con lo que tenía cargado al empezar la trama, así que lo que ve cada lado tiene como mucho 1 ms de retraso.

## Cambios en el SoC

En `rtl/SOC.v`:
- El parámetro `SIO_MAESTRO`.
- Los puertos `sio_sc`, `sio_so` y `sio_si`.
- La instancia `sio0` en la base `0x004B0000` con `cs[2]`. Queda en el decodificador como `16'h004B` y tiene su entrada `sio_dout` en el mux.
- Los cables `nes_botones` y `ps2_botones`.

No usa interrupción.

Para leer el estado de los controles, `perip_nes.v` y `perip_ps2.v` tienen una salida nueva, `buttons_out[7:0]`. Es solo un `assign` a `buttons_q` y a `out_RX`, que son los mismos datos que el CPU ya lee en el offset 0x10 de cada periférico. Nada más de esos módulos cambia.

## Registros

| Registro | Offset | Dirección | Bits | Permiso | Efecto |
|---|---:|---:|---|---|---|
| CTRL | 0x00 | 0x004B0000 | [2] CLR_ERR | W | Borra FRAME_ERR y TIMEOUT. Se lee 0 |
| STATUS | 0x04 | 0x004B0004 | [0] BUSY, [3] FRAME_ERR, [4] TIMEOUT, [5] MASTER, [6] ENLACE | R | Leer no borra nada |
| TX_DATA | 0x08 | 0x004B0008 | `{0xAA, 0x01, NES, PS2}` | R | Lo que esta consola está mandando |
| RX_DATA | 0x0C | 0x004B000C | `{0xAA, 0x01, NES, PS2}` | R | La última trama válida que llegó |
| NES_REMOTO | 0x10 | 0x004B0010 | [7:0] botones | R | El NES de la otra consola |
| PS2_REMOTO | 0x14 | 0x004B0014 | [7:0] botones | R | El teclado de la otra consola |

- ENLACE vale 1 mientras lleguen tramas válidas. Si pasan 20 ms sin ninguna (por ejemplo, con el cable suelto o la otra consola apagada), ENLACE baja y NES_REMOTO y PS2_REMOTO se leen en 0. Así no queda ningún botón pegado.
- Una trama con cabecera o comando inválido se descarta y activa FRAME_ERR.
- La lectura es registrada, igual que en `perip_ps2.v`.

Uso desde el juego (`HardwareConfig_bits.h`):

```c
unsigned int mio  = *(volatile unsigned int *)NES_DATA;  // mi control
unsigned int otro = *(volatile unsigned int *)SIO_NES;   // control de la otra consola
unsigned int tec  = *(volatile unsigned int *)SIO_PS2;   // teclado de la otra consola
int conectado = (*(volatile unsigned int *)SIO_STATUS >> 6) & 1;
```

## Rol de cada consola

El rol se escoge al sintetizar. Las dos consolas pueden llevar el mismo firmware.

```bash
cd rtl
make NANO9K.synth                    # consola maestro (por defecto)
make NANO9K.synth SIO_ROL=esclavo    # consola esclavo
```

En el maestro, `sio_sc` es salida. En el esclavo es entrada y queda en alta impedancia.

Con cuatro pantallas se forman dos parejas fijas, cada una con su propio cable: la pantalla 1 (maestro) con la 2 (esclavo), y la 3 (maestro) con la 4 (esclavo). Las pantallas 1 y 3 usan el mismo bitstream, y las 2 y 4 también.

## Cable entre consolas (Tang Nano 9K)

| Señal | Pin | Conexión |
|---|---|---|
| `sio_sc` | 82 | SC del maestro → SC del esclavo |
| `sio_so` | 81 | SO de una → SI de la otra |
| `sio_si` | 80 | SI de una ← SO de la otra |
| GND | GND | GND ↔ GND |

Estos pines están en el mismo banco que los del NES y el PS/2 (83 a 86). `sio_sc` y `sio_si` tienen pull-up.

## Prueba

`firmware/PROGRAMS/sio_test.c` imprime por la UART una línea cada vez que cambia algo:

```
L <NES local> <PS2 local> R <NES remoto> <PS2 remoto> E<enlace>
```

```bash
cd rtl
make NANO9K.fw NANO9K_FW_PROG=sio_test    # firmware para la flash de las dos consolas
```

En las placas, se carga el bitstream de maestro en una consola y el de esclavo en la otra. Luego se conecta el cable y se abre la UART de cada una a 57600. Al apretar un botón en una consola, debe cambiar la parte `R` en la otra.

Para revisarlo en simulación, armé dos consolas completas a 27 MHz (el esclavo con +500 ppm), cada una con su flash, un modelo del control NES y un modelo del teclado PS/2. Se probaron estos casos, todos con 0 fallas:
- Botones en los dos sentidos.
- Soltar botones.
- Desconectar el cable: ENLACE baja y los botones remotos quedan en 0.
- Volver a conectarlo.

```
[M] L 81 08 R 0A 10 E1
[E] L 0A 10 R 81 08 E1
```

## Recursos (Tang Nano 9K, 27 MHz)

| | LUT4 | DFF | IOB | Fmax |
|---|---|---|---|---|
| SoC sin SIO | 3047 / 8640 | 920 / 6480 | 28 | 64,6 MHz |
| SoC maestro | 3310 / 8640 | 1195 / 6480 | 31 | 93,1 MHz |
| SoC esclavo | 3152 / 8640 | 1174 / 6480 | 30 | 77,9 MHz |
