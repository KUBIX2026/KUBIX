# Periféricos MMIO y compilación del firmware

Este documento explica:

1. Cómo integrar un periférico nuevo **desde el software** en el modelo de
   memoria mapeada que usa `rtl/SOC.v`.
2. Cómo compilar el firmware con `firmware/PROGRAMS/Makefile` y las reglas
   compartidas de `firmware/makefile.inc`.

> **Regla principal:** las funciones de acceso al periférico y toda la lógica
> asociada se escriben en **C**. El ensamblador se reserva para el arranque
> (`firmware/CRT/crt0_*.S`) y para operaciones CSR que no tienen equivalente
> directo en C (`mtvec`, `mstatus`). No implementes lectura/escritura de
> registros MMIO en archivos `.S`.

---

## Consola de juegos: todo desde aquí

Seis juegos en un solo firmware: [Road Fighter](<./firmware/PROGRAMS/games/roadFigthers.c>) · [Tetris](<./firmware/PROGRAMS/games/tetris.c>) · [Breakout](<./firmware/PROGRAMS/games/breakout.c>) · [Snake](<./firmware/PROGRAMS/games/snake.c>) · [Space Invaders](<./firmware/PROGRAMS/games/spaceInvaders.c>) · [Pong](<./firmware/PROGRAMS/games/pong.c>).
Programa principal: [main.c](<./firmware/PROGRAMS/main.c>). Unión de juegos y periféricos: [kubix_extras.h](<./firmware/PROGRAMS/include/kubix_extras.h>).

### Periféricos que usan los juegos

| Periférico | Base | Uso en la consola | Archivos |
|---|---|---|---|
| Panel HUB75 64x64 | `0x0047` | Toda la imagen de menús y juegos | [RTL](<./rtl/cores/hub75>) · [hub75.h](<./firmware/PROGRAMS/include/hub75.h>) · [text.h](<./firmware/PROGRAMS/include/text.h>) |
| Control NES | `0x0049` | Menús y juegos | [RTL](<./rtl/cores/nes>) · [guía](<./rtl/cores/README_NES.md>) |
| Teclado PS/2 | `0x0048` | J = A, K = B, Espacio = Select, Enter = Start, WASD = dirección. Jugador 2 en Tetris | [RTL](<./rtl/cores/ps2>) |
| Mouse PS/2 | `0x0044` | Mover = dirección, clic izquierdo = A, clic derecho = B | [RTL](<./rtl/cores/ps2_mouse>) · [guía](<./rtl/cores/ps2_mouse/README.md>) |
| Audio I2S | `0x0046` | Efectos de sonido de los seis juegos | [RTL](<./rtl/cores/i2s>) · [sound.h](<./firmware/PROGRAMS/include/sound.h>) |
| Matriz LED MAX7219 | `0x004A` | Puntaje, vidas y animaciones | [RTL](<./rtl/cores/max7219>) · [max7219.h](<./firmware/PROGRAMS/include/max7219.h>) |
| Pantallas M5Stack (UART) | `0x0041` | Efectos: explosión, gol, carita, llamas, copa, calavera | [M5STACK.h](<./firmware/PROGRAMS/include/M5STACK.h>) · [M5STACK.c](<./firmware/PROGRAMS/include/M5STACK.c>) |
| EEPROM AT24C256 (I2C) | `0x0045` | Los 3 mejores puntajes de cada juego (sin EEPROM duran hasta apagar) | [RTL](<./rtl/cores/I2C>) · [i2_eeprom.h](<./firmware/PROGRAMS/include/i2_eeprom.h>) |
| SPI-RAM (opcional) | RAM | `make NANO9K.synth SPIRAM=1`; apagada por defecto, probada solo en simulación dentro de KUBIX | [RTL](<./rtl/cores/spiram>) · [guía](<./rtl/cores/spiram/README.md>) |
| Multijugador SIO | `0x004B` | El hardware sigue, los juegos no lo usan (acuerdo del equipo) | [RTL](<./rtl/cores/sio>) · [guía](<./rtl/cores/README_SIO.md>) |

### Diagrama de bloques

```mermaid
flowchart LR
  FLASH["Flash SPI: programa"] --> CPU["CPU FemtoRV32 RV32I, 27 MHz"]
  RAM["BRAM 8 KB o SPI-RAM"] <--> CPU
  subgraph ENT["Entradas"]
    NES["Control NES"]
    KB["Teclado PS/2"]
    MS["Mouse PS/2"]
  end
  ENT --> CPU
  subgraph SAL["Salidas"]
    HUB["Panel HUB75"]
    I2S["Audio I2S"]
    MAX["Matriz MAX7219"]
    M5["Pantallas M5Stack"]
  end
  CPU --> SAL
  CPU <--> EE["EEPROM I2C: puntajes"]
```

Diagramas del SoC y del flujo hardware/software: [bloques del SoC](<./rtl/docs/SOC_block_diagram.png>) · [flujo HW/SW](<./rtl/docs/hw_sw_flow.png>).

### Diagrama de flujo de las pantallas

```mermaid
stateDiagram-v2
  [*] --> Espera
  Espera --> MenuJuegos: A
  MenuJuegos --> Espera: B
  MenuJuegos --> Modo: A
  Modo --> Puntajes: Select
  Puntajes --> Modo: B
  Modo --> MenuJuegos: B
  Modo --> Partida: A
  Partida --> Pausa: Start
  Pausa --> Partida: A o Start
  Pausa --> MenuJuegos: B
  Partida --> FinDePartida: termina
  FinDePartida --> Partida: A
  FinDePartida --> Modo: B
```

Dos jugadores: Pong (dos paletas) y Tetris (control NES contra teclado).

```mermaid
flowchart TD
  A["Iniciar mouse, matriz, sonido y puntajes"] --> B["Leer tecla de la cola (la llena la interrupción)"]
  B --> C["Avanzar el juego según el tiempo"]
  C --> D["Dibujar solo lo que cambió"]
  D --> E["Sonido, M5Stack y MAX7219"]
  E --> B
```

## 1. El modelo actual: ventanas MMIO de 64 KB

Todo periférico se ve como memoria:

```text
CPU FemtoRV32
   │  mem_addr / mem_wdata / mem_wmask / mem_rstrb
   ▼
Decodificador de direcciones (SOC.v)
   │  cs[9:0]  (one-hot)
   ▼
Periférico (peripheral_uart, hub75, peripheral_nes, …)
   │  d_out / interrupt_request
   ▼
Mux de lectura → mem_rdata → CPU
```

El decodificador actual usa `mem_addr[31:16]`, por lo que **cada periférico
ocupa una ventana alineada a 64 KB**. La dirección base termina en `0000`.

| Ventana | Base | Selección | Estado |
|---|---:|---|---|
| Flash SPI | `0x00800000` | `mem_addr[31:22]` | 4 MB; el código arranca en `0x00820000` |
| UART | `0x00400000` | `cs[5]` | Activo |
| HUB75 | `0x00470000` | `cs[8]` | Activo |
| NES | `0x00490000` | `cs[9]` | Activo (`peripheral_nes`) |
| SIO multijugador | `0x004B0000` | `cs[2]` | Activo (`perip_sio`, manda NES y PS/2 a la otra consola, ver `rtl/cores/README_SIO.md`) |
| RAM | por defecto | `cs[0]` | BRAM de 8 KB (2048 palabras de 32 bits); con `-DSPIRAM` (Tang Nano 9K), la SPI-RAM (ver 1.2) |

Puntos importantes del modelo:

- Solo se decodifica la parte alta `mem_addr[31:16]`. La parte baja es el
  offset dentro del periférico.
- Los periféricos actuales reciben `addr[4:0]`, así que **solo se distinguen
  32 bytes de offsets**. Por ejemplo, `0x10`, `0x30`, `0x50`… apuntan al mismo
  registro interno.
- Cualquier dirección que no coincida con una ventana conocida cae en RAM.
  Por eso un periférico nuevo **debe añadirse también al decodificador RTL**;
  no basta con definir macros en C.
- La ventana de flash tiene prioridad: si `flash_sel` está activo, `cs` se
  fuerza a cero.

### 1.1 Ejemplo canónico: el periférico NES

`rtl/cores/nes/perip_nes.v` implementa el modelo que se usa como referencia:

| Registro | Offset | Dirección | Bits | Acceso | Efecto |
|---|---:|---:|---|---|---|
| `NES_BUTTONS` | `0x10` | `0x00490010` | `[7:0]` A, B, Select, Start, Up, Down, Left, Right | R | Devuelve el estado; **la lectura limpia la interrupción pendiente** |

La interrupción se activa cuando cambia el estado de los botones y se limpia
cuando el CPU lee `0x00490010`. El firmware actual la atiende así:

```c
void __attribute__((interrupt)) isr(void) {
  uint8_t p = (uint8_t)(*(volatile uint32_t *)(NES_BASE + 0x10) & 0xFF);
  /* ... encolar el evento ... */
}
```

### 1.2 La SPI-RAM como RAM del procesador (`-DSPIRAM`)

En la Tang Nano 9K se puede usar como RAM del procesador la SPI-RAM del grupo
SPI_RAM (apagado por defecto: sin el modulo se usa la BRAM de 8 KB):
4 memorias APS6404L de 8 MB en modo QPI con un SN74HCS138
([KUBIX2026/SPI_RAM](https://github.com/KUBIX2026/SPI_RAM)). La pila, las
variables y el código `.fastcode` viven ahí; el código sigue corriendo desde la
flash. Los juegos no cambian.

| Qué | Dónde |
|---|---|
| Activarlo | `make NANO9K.synth SPIRAM=1`. Sin esa opcion, BRAM. |
| Núcleo | `rtl/cores/spiram/`: los 12 archivos de `spiram_ctrl`, copiados sin cambios de KUBIX2026/SPI_RAM (commit 4311d36). |
| Conexión al bus | `rtl/cores/spiram/spiram_mem.v` (nuevo), instanciado en `SOC.v` en lugar de la BRAM. |
| Pines | `boards/gowin/kubix_tang_nano_9k_spiram.cst` (provisionales). |
| Pruebas | `make sim_spiram_mem` y `make sim_quark_flash_spiram` (desde `rtl/`); `firmware/PROGRAMS/spiram_test.c`. |

Cómo funciona:

- Ventana: la de la RAM (`cs[0]`, todo lo que no es flash ni periférico). La
  CPU direcciona 24 bits y el bit 23 elige la flash, así que la RAM queda en
  la memoria 0 de la SPI-RAM; el código puede usar `0x000000`-`0x3FFFFF`
  (4 MB, por debajo de la UART). Los enlazadores actuales declaran 128 KB
  (`0x20000`), que ahora son reales: con la BRAM se repetían cada 8 KB.
- Espera: cada acceso es una trama QPI. `spiram_mem` sube `ram_busy`, que va a
  `mem_rbusy` (junto con la flash) y a `mem_wbusy`, y la CPU espera. En
  simulación, a 27 MHz: hasta 80 ciclos un `lw`, 63 un `sw`.
- Escrituras de 8 y 16 bits: `spiram_ctrl` escribe palabras de 32 bits, así que
  un `sb` o `sh` se hace como lectura, mezcla y escritura (hasta 141 ciclos).
- Arranque: tras el reset, la SPI-RAM se inicializa unos 165 µs. Un acceso en
  ese tiempo espera; `spiram_mem` guarda la petición y la entrega después
  (`spiram_ctrl` ignora las peticiones durante la inicialización).
- Rendimiento con los juegos (`main.c`, simulación de 592 ms): el menú hace las
  mismas 12288 escrituras al panel que con la BRAM, en el mismo orden, y
  termina de dibujarse a los 337,3 ms (336,4 ms con la BRAM); la imagen final
  del panel es idéntica. El menú casi no usa la RAM; el tiempo se va sobre todo
  en leer instrucciones de la flash.

Pines: provisionales. Están en la sección SPI-RAM de
`boards/gowin/kubix_tang_nano_9k.cst`, junto con la asignación recomendada (la
que se probó en placa). Confirmarlos con la serigrafía antes de conectar.

Alimentación: el módulo es de 3,3 V (APS6404L-3SQR). Puede alimentarse desde
otra fuente para no cargar la placa, pero siempre con la tierra común con la
Tang Nano 9K. Cableado (lecciones de la prueba en placa del grupo SPI_RAM):
jumpers cortos; datos, control y SCLK por separado (sin cinta común); un
retorno de tierra junto a las SIO.

Reset: el botón de reset reinicia el SoC y el controlador vuelve a
inicializar las memorias, que siguen encendidas en modo QPI; en la prueba en
placa, después de presionar reset `spiram_test` volvió a dar todo OK. Si la
RAM dejara de responder, apagar y encender el módulo.

Consola serie en la Tang Nano 9K: el puente USB de la placa no siempre toma
la velocidad que pide picocom. Antes de abrirla, y otra vez cada vez que corre
openFPGALoader:

```bash
sudo sh -c 'stty -F /dev/ttyUSB1 9600; stty -F /dev/ttyUSB1 57600 raw -echo; timeout 1 cat /dev/ttyUSB1 > /dev/null'
sudo picocom -b 57600 /dev/ttyUSB1
```

---

## 2. Añadir un periférico nuevo desde el software

Antes de escribir C, el periférico debe existir en RTL y estar conectado en `rtl/SOC.v` (decodificador, instancia, mux de lectura y, si aplica, línea de interrupción). Esta guía cubre la parte software una vez que existe ese contrato.

### Paso 1: fijar el contrato hardware/software

Antes de tocar código, documenta el contrato. Ejemplo para un periférico
hipotético `EVENT` en `0x00440000`:

| Registro | Offset | Dirección | Bits | Acceso | Reset | Efecto |
|---|---:|---:|---|---|---:|---|
| `EVENT_DATA` | `0x10` | `0x00440010` | `[7:0]` | R | 0 | Devuelve el evento pendiente; la lectura lo limpia |
| `EVENT_CTRL` | `0x14` | `0x00440014` | `[0]` enable | R/W | 0 | Habilita el periférico |

El contrato debe responder al menos:

- Dirección base (alineada a 64 KB) y offsets.
- Anchura real de cada campo y qué bits se ignoran.
- Si es lectura, escritura o ambas.
- Si la lectura o la escritura tienen efectos secundarios.
- Cómo se reconoce/limpia una interrupción.
- Valor de reset.

Mantén este contrato en un único sitio y sincronizado con `rtl/SOC.v` y con el módulo del periférico. Si cambia el RTL, cambia el contrato y el software.

### Paso 2: reservar la base y los offsets

El sitio canónico para las bases es
`firmware/LIBFEMTORV32/HardwareConfig_bits.h`. Añade ahí las constantes:

```c
/* firmware/LIBFEMTORV32/HardwareConfig_bits.h */
#define EVENT_BASE          0x00440000u
#define EVENT_DATA_OFFSET   0x10u
#define EVENT_CTRL_OFFSET   0x14u
```

Si el proyecto usa además `firmware/PROGRAMS/include/peripheral_registers.h`,
mantén los mismos valores allí o incluye la cabecera canónica. No dupliques
direcciones con valores distintos.

> `HardwareConfig_bits.inc` es la versión para ensamblador. No lo uses para
> programar periféricos en C. Si algún `.S` necesita una constante nueva,
> actualízalo también, pero la lógica sigue en C.
>
> El generador `firmware/LIBFEMTORV32/gen_hardwareconfig_bits.sh` apunta a
> `../../RTL/DEVICES/HardwareConfig_bits.v`, que no existe en este repositorio.
> Por eso las cabeceras se editan a mano; no ejecutes ese script esperando
> que regenere el mapa actual.

### Paso 3: crear la API C del periférico

Crea una cabecera y un `.c` por periférico. Por ejemplo:

```c
/* firmware/PROGRAMS/include/event.h */
#ifndef EVENT_H
#define EVENT_H

#include <stdint.h>
#include "HardwareConfig_bits.h"

#define EVENT_REG(offset) \
  (*(volatile uint32_t *)((uintptr_t)(EVENT_BASE) + (uintptr_t)(offset)))

#define EVENT_DATA  EVENT_REG(EVENT_DATA_OFFSET)
#define EVENT_CTRL  EVENT_REG(EVENT_CTRL_OFFSET)

void     event_init(void);
uint32_t event_read(void);   /* lectura con efecto: limpia el evento */
void     event_enable(int on);

#endif
```

```c
/* firmware/PROGRAMS/event.c */
#include "include/event.h"

void event_init(void) {
  EVENT_CTRL = 0;
  (void)EVENT_DATA;   /* descarta un evento pendiente */
}

uint32_t event_read(void) {
  return EVENT_DATA & 0xFFu;   /* una sola lectura */
}

void event_enable(int on) {
  EVENT_CTRL = on ? 1u : 0u;
}
```

Reglas de implementación:

- Usa `volatile uint32_t` para que el compilador no elimine ni cachee el
  acceso.
- No leas dos veces un registro con efecto secundario. Guarda el valor en una
  variable local.
- No uses `memcpy`, estructuras empaquetadas ni accesos de 8/16 bits para
  registros que el RTL espera de 32 bits.
- No mezcles la API del periférico con la lógica del juego o de la aplicación.
- Documenta en el `.h` qué hace cada acceso, especialmente los que limpian
  interrupciones.

### Paso 4: añadir el `.c` a la compilación

`firmware/PROGRAMS/Makefile` compila **un único archivo fuente por programa**
(`main.c` → `main.o`). Las fuentes auxiliares se incluyen desde `main.c`, como
ya se hace con `assets.c` y los juegos:

```c
#include "event.c"
```

Alternativas válidas:

- Incluir el `.c` desde `main.c` (patrón actual del repositorio).
- Mover el driver a `firmware/LIBFEMTORV32/`, añadirlo a `OBJECTS` en
  `firmware/LIBFEMTORV32/Makefile` y reconstruir la librería con
  `make -C firmware libs`.
- Ampliar `firmware/PROGRAMS/Makefile` con reglas de objetos y enlazado
  múltiple, si el programa deja de ser una sola unidad de traducción.

No compiles el mismo `.c` dos veces (por ejemplo, incluido en `main.c` y
además listado como objeto), o tendrás símbolos duplicados.

### Paso 5: interrupciones (opcional)

Si el periférico genera interrupción, el flujo es:

1. Inicializar el periférico y dejar su IRQ limpia.
2. Instalar `mtvec` con la dirección del ISR.
3. Habilitar interrupciones globales con `mstatus.MIE`.
4. En el ISR, **leer o escribir el registro de reconocimiento** para limpiar
   la fuente. Si no se limpia, la interrupción se repite indefinidamente.
5. Sacar del ISR el mínimo trabajo posible: guardar el evento y volver.

```c
static volatile uint32_t event_count;

void __attribute__((interrupt)) isr(void) {
  uint32_t v = event_read();   /* lectura que reconoce/limpia la IRQ */
  event_count += v;
}

int main(void) {
  event_init();

  asm volatile("csrw mtvec, %0" ::"r"(isr));
  asm volatile("csrsi mstatus, 8");   /* MIE = bit 3 */

  for (;;) {
    uint32_t n = event_count;
    /* ... procesar n eventos fuera del ISR ... */
  }
}
```

Notas:

- `volatile` evita que el compilador cachee la variable compartida, pero no
  la hace atómica. Si actualizas estructuras de varios campos desde el ISR y
  desde `main`, protege la sección crítica deshabilitando `MIE` y
  restaurándolo después.
- El ISR debe ser corto. Encola eventos y procesa en el bucle principal.
- Si eliges sondeo, también debes leer el registro de reconocimiento para
  limpiar la IRQ; si dejas la interrupción habilitada y no la limpias, el CPU
  entra en tormenta de interrupciones.
- El ensamblador inline de `mtvec`/`mstatus` es la única excepción razonable.
  Puedes envolverlo en funciones C pequeñas, pero no muevas la lógica del
  periférico a `.S`.

### Paso 6: verificar

- Compila y revisa que el `.hex` se regenera.
- Comprueba que la dirección base no choca con otra ventana.
- Si hay IRQ, verifica que una lectura del registro la limpia.
- Prueba primero por sondeo; después añade la interrupción.
- Ejecuta `make -n` para ver el comando real antes de compilar.
- Si trabajas con simulación, añade el periférico al testbench o usa el
  testbench existente.

### Checklist rápido

- [ ] El periférico existe y está decodificado en `rtl/SOC.v`.
- [ ] La base está alineada a 64 KB y no se solapa.
- [ ] Las macros de base/offset están en una sola cabecera.
- [ ] La API está en C, con `volatile` y accesos de 32 bits.
- [ ] Los registros con efecto secundario se leen una sola vez.
- [ ] La IRQ se limpia en el ISR.
- [ ] El ISR es corto y no hace esperas largas.
- [ ] El `.c` está incluido o enlazado exactamente una vez.
- [ ] El `.hex` actualizado se copió a `rtl/` si se va a sintetizar.

---

## 3. Compilar el firmware

### 3.1 Estructura del sistema de compilación

```text
firmware/
├── Makefile                 # objetivos libs y terminal
├── config.mk                # variables por defecto (ARCH, ABI, OPTIMIZE, …)
├── makefile.inc             # reglas y flags compartidos
├── CRT/                     # arranque, enlazadores y syscalls
├── LIBFEMTORV32/            # librería de soporte hardware (C y algo de .S)
├── TOOLS/firmware_words     # convierte ELF → HEX para $readmemh
└── PROGRAMS/
    ├── Makefile             # lista ALL_PROGRAMS e incluye ../makefile.inc
    ├── main.c               # programa principal
    ├── games/               # juegos incluidos desde main.c
    └── include/             # cabeceras de periféricos
```

`firmware/makefile.inc` incluye `firmware/config.mk` y define:

- Toolchain RISC-V (se descarga automáticamente si falta).
- Flags `-march=$(ARCH) -mabi=$(ABI)`.
- Reglas `%.o`, `%.elf`, `%.baremetal.elf`, `%.hex`, `%.spiflash.elf`,
  `%.spiflash.bin`, `%.prog`, `%.simProg`, `%.list`.
- Conversión ELF → HEX con `firmware_words`.

### 3.2 Preparar la toolchain y las librerías

Desde la raíz del repositorio:

```bash
make -C firmware libs
```

Eso compila `firmware/LIBFEMTORV32/libfemtorv32.a` y los objetos de
`firmware/CRT/` (`crt0_baremetal.o`, `crt0_spiflash.o`, `syscalls.o`).

Si la toolchain RISC-V no está instalada, la primera compilación intentará
descargarla en `firmware/TOOLCHAIN/`. También se compila
`firmware/TOOLS/firmware_words` si falta.

### 3.3 Objetivos disponibles en `firmware/PROGRAMS`

Trabaja desde `firmware/PROGRAMS`:

```bash
cd firmware/PROGRAMS
```

| Objetivo | Resultado |
|---|---|
| `make main.hex` | Enlaza `main.baremetal.elf` (dirección `0x0`), genera `main.hex`, lo copia a `firmware/firmware.hex` y escribe `firmware/firmware.txt` |
| `make main.baremetal.elf` | Solo el ELF baremetal en `0x0` |
| `make main.elf` | Ejecutable tipo femtOS (convención del proyecto: `0x10000`) con `crt0_baremetal.o` |
| `make main.list` | Desensamblado de `main.baremetal.elf` |
| `make main.spiflash.elf` | ELF para flash con `CRT/spiflash_$(BOARD).ld` (origen `0x00820000`) |
| `make main.spiflash.bin` | Binario plano para flash |
| `make main.simProg` | Genera `firmware/firmware.hex` y `firmware/flash.hex` desde el binario SPI |
| `make main.prog` | Programa la flash con `iceprog`/`icesprog` según `BOARD` |
| `make everything` | Intenta construir todos los `ALL_PROGRAMS` |
| `make clean` | Borra `.o`, `.elf`, `.hex`, `.bin`, `.list`, etc. |

### 3.4 Variables y opciones

Los valores por defecto están en `firmware/config.mk`:

| Variable | Valor por defecto | Efecto |
|---|---|---|
| `ARCH` | `rv32i` | `-march`; no cambiar salvo que el CPU lo soporte |
| `ABI` | `ilp32` | `-mabi` |
| `OPTIMIZE` | `-O3` | Nivel de optimización (`-O0`, `-O2`, `-Os`, …) |
| `RAM_SIZE` | `8192` | Tamaño pasado a `firmware_words -ram`; debe coincidir con la BRAM del RTL |
| `DEVICES` | vacío | Macros `-D...` para C y `-defsym ...` para ensamblador |
| `BOARD` | `testbench` | Selecciona `CRT/spiflash_$(BOARD).ld` en el flujo SPI |
| `RVUSERCFLAGS` | vacío | Flags extra solo para compilación C |
| `RVUSERASFLAGS` | vacío | Flags extra solo para ensamblador |

La BRAM actual del SoC es `ADDR_WIDTH=11` en `rtl/SOC.v`, es decir,
2048 palabras × 4 bytes = **8192 bytes**. `firmware/CRT/baremetal.ld` también
declara `LENGTH = 8K`. Si cambias uno, cambia el otro. Con `-DSPIRAM` (sección
1.2) la RAM es la SPI-RAM: `RAM_SIZE` y `firmware.hex` ya no inicializan nada,
y el programa llega por la flash.

Valores de `BOARD` con enlazador disponible:

- `testbench`
- `fomu`
- `icebreaker`
- `icebreaker_run_from_flash`
- `icestick`
- `icesugar_nano`

El enlazador SPI siempre coloca el código en `0x00820000`, que es la dirección
de reset configurada en `rtl/SOC.v` (`FLASH_RESET_ADDR`).

### 3.5 Ejemplos de compilación

Compilación normal del programa principal:

```bash
cd firmware/PROGRAMS
make main.hex
```

Optimizar por tamaño:

```bash
make main.hex OPTIMIZE=-Os
```

Añadir macros de compilación:

```bash
make main.hex DEVICES="-DDEBUG -DFEATURE_X"
```

Cambiar el tamaño de RAM (solo si el RTL y el enlazador coinciden):

```bash
make main.hex RAM_SIZE=8192
```

Construir el binario para flash:

```bash
make main.spiflash.bin BOARD=testbench
```

Ver el comando sin ejecutarlo:

```bash
make -n main.hex
```

Limpiar:

```bash
make clean
```

### 3.6 Del HEX al RTL

`make main.hex` deja la imagen en `firmware/firmware.hex`. El flujo RTL lee
`./firmware.hex` desde `rtl/`, así que copia el archivo antes de sintetizar:

```bash
cp firmware/firmware.hex rtl/firmware.hex
```

Después, desde `rtl/`, ejecuta el objetivo de la placa correspondiente
(por ejemplo `make build_gw2ar_eq144`, `make build_tang_primer_25k`, etc.).

---

## 4. Convenciones y errores frecuentes

### Convenciones

- **C, no ensamblador.** La lógica de periféricos, el ISR y las funciones de
  acceso se escriben en C. El ensamblador solo para arranque y CSR.
- Una cabecera y un `.c` por periférico, con nombres claros (`event.h`,
  `event.c`).
- Las direcciones y offsets viven en una sola cabecera; no los repitas como
  literales en varios archivos.
- Accesos siempre de 32 bits, alineados y con `volatile`.
- Los registros con efecto secundario se leen una vez.
- El ISR limpia la interrupción y hace el mínimo trabajo posible.
- Documenta el contrato (offset, bits, reset, efecto) junto al código.

## 5. Referencias rápidas en el repositorio

- Modelo MMIO y decodificador: `rtl/SOC.v`.
- SPI-RAM como RAM: `rtl/cores/spiram/` (README y `spiram_mem.v`), sección 1.2.
- Periférico de referencia: `rtl/cores/nes/perip_nes.v`.
- Mapa de bases para C: `firmware/LIBFEMTORV32/HardwareConfig_bits.h`.
- Mapa extendido/legado: `firmware/PROGRAMS/include/peripheral_registers.h`.
- ISR y uso del periférico: `firmware/PROGRAMS/main.c`.
- Flags y reglas: `firmware/config.mk`, `firmware/makefile.inc`.
- Objetivos de programa: `firmware/PROGRAMS/Makefile`.
- Enlazadores: `firmware/CRT/baremetal.ld`, `firmware/CRT/spiflash_*.ld`.

### EEPROM AT24C256 en Tang Nano 9K

Desde la raíz de KUBIX, `make -C rtl eeprom` sintetiza el periférico para
Gowin y comprueba el driver con el compilador RISC-V. La netlist queda en
`rtl/build/eeprom/perip_i2c.json`. El SoC completo incorpora este mismo RTL.

El controlador I²C de KUBIX está en `0x00450000`. SCL usa el pin 48
y SDA el 49. La AT24C256 tiene 32 KiB, con direcciones internas de
`0x0000` a `0x7FFF`. Con el reloj de 27 MHz, el driver configura SCL a 25 kHz.

Desde el firmware, incluye `include/i2_eeprom.h` e inicializa el controlador
con `i2c_init(27000000u)`. Después, `eeprom_detect(&device)` busca una única
dirección I²C entre `0x50` y `0x57`. Declara `device` como `uint8_t` y
comprueba que cada operación devuelva `HW_I2C_OK` antes de continuar.
La detección devuelve `HW_I2C_NACK` si ninguna dirección responde y
`HW_I2C_MULTIPLE` si responden varias.

Usa `eeprom_write_at(device, offset, valor)` para escribir un byte y
`eeprom_read_at(device, offset, buffer, cantidad)` para leer uno o varios.
La escritura sondea la memoria hasta que termina su ciclo interno.
Las funciones `eeprom_read`, `eeprom_write`, `eeprom_read_block` y
`eeprom_write_block` usan la dirección fija `EEPROM_ADDR` (por defecto `0x50`).

### EEPROM AT24C256 en iCEBreaker

Desde la raíz, `make -C rtl ICEBREAKER.all` sintetiza y programa el SoC y
graba el firmware de juegos en la flash SPI a partir de `0x20000`.
Para compilar sin programar, usa `make -C rtl ICEBREAKER.synth` y
`make -C firmware/PROGRAMS BOARD=icebreaker main.spiflash.bin`.

El maestro I²C ocupa la dirección base `0x00460000`. El archivo
`rtl/boards/ice40/i2c.pcf` asigna SCL a P2_9 (20) y SDA a P2_3 (21).
Usa pull-ups externos a 3,3 V y una tierra común. La biblioteca
`firmware/PROGRAMS/include/i2_eeprom.h` usa la dirección de 7 bits
`0x50` por defecto. El menú inicializa el controlador a 12 MHz con
SCL nominal de 25 kHz. El arranque conserva el contenido de la EEPROM.

### Audio I²S en iCEBreaker

I²S comparte la dirección base con I²C y los pines con el mando NES.
Desconecta el mando antes de conectar el MAX98357A. Usa BCLK en P2_2
(25), LRC en P2_1 (27) y DIN en P2_7 (26). El perfil de audio desactiva
el mando NES. El teclado PS/2 permanece disponible en ambos perfiles.

Compila con `make -C rtl ICEBREAKER.synth ICEBREAKER_PMOD=i2s`.
Para programar la placa y el firmware, usa `make -C rtl ICEBREAKER.all ICEBREAKER_PMOD=i2s`.
El controlador de audio se incluye en `libfemtorv32.a`. Actualiza la biblioteca
con `make -C firmware/LIBFEMTORV32 libfemtorv32.a` e incluye `i2s/i2s.h`
en la aplicación. Configura el divisor con `i2s_config`, carga muestras de
8 bits en la FIFO y activa la reproducción con `i2s_start`. El perfil habilita
el periférico. El menú de juegos no genera sonido por sí solo.

Para volver al perfil I²C con NES, desconecta el amplificador y ejecuta
`make -C rtl ICEBREAKER.all`.

### Mouse PS/2 en KUBIX

En la Tang Nano 9K, conecta el reloj del mouse al pin FPGA **31** y los
datos al **32**. Usa masa común y señales de drenador abierto con pull-ups
a 3,3 V en el lado FPGA. El [README del periférico](rtl/cores/ps2_mouse/README.md)
describe el byte de eventos y la simulación.

El mouse usa la base MMIO `0x00440000`. Incluye `ps2_mouse.h` desde
LIBFEMTORV32 y llama a `ps2_mouse_init()` al arrancar. En la rutina de
interrupción, consulta `ps2_mouse_interrupt_pending()` y, si hay un evento,
llama a `ps2_mouse_read_event()` para leerlo y reconocer la interrupción.
Los bits 0 y 1 indican los clics izquierdo y derecho, los bits 2 y 3 la rueda
y los bits 4 a 7 las direcciones arriba, abajo, izquierda y derecha.

| Registro | Dirección | Uso |
|---|---|---|
| INIT | `0x0044000C` | Escribir 1 para iniciar el mouse |
| DATA | `0x00440010` | Último evento. La lectura reconoce la interrupción |
| DONE | `0x00440014` | Bit 0 indica un evento pendiente |
| PACKETS | `0x00440018` | Número de paquetes completos desde el reset |
