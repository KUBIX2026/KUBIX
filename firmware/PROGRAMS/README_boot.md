# Compilar un programa C para la Flash de arranque (KUBIX)

Convierte tu programa C en el `.bin` que se quema en la Flash de arranque
del SoC. El CPU arranca leyendo desde la Flash en `0x00820000`.

## Qué necesitas

1. **Toolchain RISC-V**: `riscv64-unknown-elf-gcc` (y `-ld`, `-objcopy`).
   - Ubuntu/Mint: `sudo apt install gcc-riscv64-unknown-elf`
   - O el toolchain SiFive del repo.
2. Estos 3 archivos (van juntos):
   - `Makefile.boot` — las recetas.
   - `crt0_min.S` — arranque mínimo (pone la pila, salta a `main`).
   - `boot_min.ld` — mapa de memoria (código en `0x00820000`).

## Cómo escribir tu programa

- Debe tener `int main(void)`.
- Es **baremetal**: no uses `printf`, `malloc`, ni librería estándar.
- Habla con los periféricos por sus direcciones (ver
  `include/peripheral_registers.h`). Ejemplo completo: `uart_boot.c`.
- `spiram_test.c` es otro ejemplo: prueba la SPI-RAM como RAM (SoC con
  `-DSPIRAM`) y escribe `SPIRAM-RAM: PASS` por UART. Lo usa
  `make sim_quark_flash_spiram` desde `rtl/`.

## Comandos

```bash
# compilar tu_programa.c -> tu_programa.bin
make -f Makefile.boot PROG=tu_programa

# además generar flash.hex (para simular en el bench)
make -f Makefile.boot PROG=tu_programa hex

# ver las instrucciones (desensamblado)
make -f Makefile.boot PROG=tu_programa list

# borrar lo generado
make -f Makefile.boot PROG=tu_programa clean
```

## Quemar en la Flash

El `.bin` se quema en el **offset `0x20000`** de la Flash (inicio de página,
sin relleno). Ese offset no es casual: la Flash se mapea en `0x00800000` y el
CPU arranca en `0x00820000`, así que `0x820000 - 0x800000 = 0x20000`.

Con el grabador: borra el sector de `0x20000`, graba el `.bin` ahí, y
verifica leyendo de vuelta (debe empezar con los mismos bytes del `.bin`).

## Nota sobre el arranque

`crt0_min.S` es el mínimo: pone la pila y salta a `main`. No copia datos
inicializados ni limpia `.bss`. Si tu programa usa variables globales
inicializadas o grandes arreglos en cero, avisa: haría falta un crt0 más
completo (como `crt0_spiflash.S`).
