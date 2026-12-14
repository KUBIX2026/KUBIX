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
| RAM | por defecto | `cs[0]` | 8 KB (2048 palabras de 32 bits) |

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
declara `LENGTH = 8K`. Si cambias uno, cambia el otro.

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

### Audio I²S en Tang Nano 9K (Equipo I)

El periférico `perip_i2s` está en `0x00460000` (`cs[6]`) y saca audio por
I²S hacia un amplificador MAX98357A. Los pines están en
`rtl/boards/gowin/kubix_tang_nano_9k.cst`: BCLK en el 68, LRC en el 69 y DIN
en el 70 (LVCMOS33). Alimenta el MAX98357A desde el pin de 5 V, con tierra
común y `SD_MODE` en alto. La sección anterior describe un perfil viejo del
iCEBreaker en el que I²S e I²C compartían `0x00460000`; en el `SOC.v` actual
I²C está en `0x00450000` e I²S en `0x00460000`.

| Registro | Offset | Dirección | Bits | Acceso | Efecto |
|---|---:|---:|---|---|---|
| CONTROL | `0x0` | `0x00460000` | `[0]` EN, `[1]` FLUSH, `[2]` CLR_ERR | R/W | EN arranca o para el transmisor al final de la trama; FLUSH vacía la FIFO y CLR_ERR borra las banderas (pulsos, leen 0) |
| STATUS | `0x4` | `0x00460004` | `[10:0]` LEVEL, `[16]` EMPTY, `[17]` FULL, `[18]` UNDERFLOW, `[19]` OVERFLOW, `[20]` RUN | R | Sin efecto al leer; UNDERFLOW y OVERFLOW quedan en 1 hasta CLR_ERR |
| DATA | `0x8` | `0x00460008` | `[7:0]` muestra u8 (128 = silencio) | W | Mete la muestra en la FIFO de 1024; con la FIFO llena se descarta y sube OVERFLOW |
| CLKDIV | `0xC` | `0x0046000C` | `[15:0]` DIV | R/W | `Fs = 27 MHz / (32 · DIV)`; solo se escribe con RUN = 0 y DIV ≥ 4 |

Con la FIFO vacía el periférico transmite silencio y marca UNDERFLOW, así
que BCLK y LRCLK no se detienen entre sonidos. El firmware usa `DIV = 53`:
`27 MHz / (32 · 53) = 15 919.8 Hz`, dentro del rango de 16 kHz del MAX98357A.
Con `DIV = 49` saldrían 17 219 Hz, que el amplificador no acepta.

En el firmware, `firmware/PROGRAMS/include/i2s/` tiene el driver (`i2s.h`,
`i2s.c`), el sonido de una voz (`hal_sonido.h`, `hal_sonido.c`), los
sonidos (`sonidos.c`, `sonidos.h`) y `efectos.c`, que decide qué suena en
cada evento del menú y de los juegos. `main.c` llama a `sonido_iniciar()` al
arrancar y a `audio_servicio()` en cada vuelta del bucle; para sonar algo
desde C basta con `SONAR(nombre)`.

- `audio_servicio()` deja 1020 muestras en la FIFO, 64 ms de sonido por
  delante. Corre desde la RAM y lee la flash de a 4 muestras. En
  `make sim_audio`, llenar la FIFO desde vacía tomó 39 919 ciclos para 1020
  muestras: unos 39 ciclos por muestra, o sea 39 × 15 919.8 / 27·10⁶ = 2.3 %
  de la CPU mientras suena algo. Sin nada sonando vuelve en la primera
  comparación (la versión anterior gastaba 208 ciclos por muestra escribiendo
  silencio y 614 por muestra de sonido, 12 % y 36 % de la CPU).
- Un efecto nuevo corta el anterior (FLUSH). Si la FIFO se vacía a mitad de
  un sonido, `sonido_huecos()` lo cuenta.

Para agregar un sonido, pon el WAV en `firmware/PROGRAMS/ASSETS/SONIDOS/`,
agrega una línea a `sonidos.txt` (nombre, archivo, recorte y pico) y ejecuta
`make sonidos` desde `firmware/PROGRAMS`. `wav2sonidos.py` lo remuestrea a
15 919.8 Hz con un filtro sinc de banda limitada y escribe `sonidos.c` y
`sonidos.h`.

Pruebas:

- `make -C rtl sim_audio` simula el `SOC.v` completo con un modelo de la
  flash SPI y corre `firmware/PROGRAMS/audio_test.c`. Revisa las lecturas de
  los registros, el costo de `audio_servicio()`, la detección de huecos y que
  `SONIDO_beep` salga completo por los pines I²S.
- En la placa, compila la prueba con `make -C rtl NANO9K.fw
  NANO9K_FW_PROG=audio_test` y grábala como el `main`. Por la UART
  (57 600 baud) reporta cada prueba; después toca todos los efectos en orden.
  El `beep` es un La4 (440 Hz): sirve para medir LRCLK con el osciloscopio.

### Mouse PS/2 en KUBIX

El mouse usa la base MMIO `0x00440000`. El teclado usa `0x00480000`
y el control NES usa `0x00490000`. Al igual que el teclado, el mouse
entrega los ocho bits de botones en el offset `0x10`, en orden de menor a
mayor peso: A, B, Select, Start, Up, Down, Left, Right. Los clics izquierdo
y derecho se leen como A y B, y la rueda como Select y Start.

En firmware, incluye `ps2_mouse.h` desde LIBFEMTORV32. Llama a
`ps2_mouse_init()` al arrancar y guarda el contador que retorna. Pasa un
puntero a ese contador y a un `uint8_t` a `ps2_mouse_poll()` en el bucle
principal. Cuando retorna 1, el byte de salida se puede procesar con el mismo
mapa de botones que usa el teclado. El mouse entrega muestras por paquete.
Un desplazamiento puede repetirse en paquetes seguidos o quedar en el último
paquete cuando el mouse se detiene.

| Registro | Dirección | Uso |
|---|---|---|
| INIT | `0x0044000C` | Escribir 1 para iniciar el mouse |
| DATA | `0x00440010` | Último paquete traducido a botones NES |
| DONE | `0x00440014` | Pulso de paquete completo |
| PACKETS | `0x00440018` | Contador persistente usado por la librería |

El mouse forma parte del SoC. Para asignar sus pines en Tang Nano 9K, pasa
al objetivo `build_tang_nano_9k_ps2` un archivo adicional con
`NANO9K_MOUSE_CST=/ruta/mouse.cst`. Ese archivo debe asignar los pines
`ps2_clk_m` y `ps2_dat_m` al cableado real. Ambas líneas son
bidireccionales de drenador abierto.
