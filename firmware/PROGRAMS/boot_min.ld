/* Linker minimo de ARRANQUE para la prueba del LED (camino B).
 * Archivo NUEVO, propio; no toca los linkers del grupo.
 *
 * El codigo va a la Flash, origen 0x00820000 (lo que el CPU pide al
 * arrancar: RESET_ADDR). No hay .data que copiar ni .bss que limpiar en
 * este programa, asi que el linker es minimo: solo .text en Flash y la
 * pila al tope de la RAM.
 */
OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY {
    FLASH (rx)  : ORIGIN = 0x00820000, LENGTH = 0x100000
    RAM   (rwx) : ORIGIN = 0x00000000, LENGTH = 0x20000
}

SECTIONS {
    .text : {
        . = ALIGN(4);
        *(.text.start)   /* el _start va primero */
        *(.text)
        *(.text*)
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    /* este programa no usa datos inicializados ni bss; si aparecieran,
       se descartan para mantener el binario minimo */
    /DISCARD/ : {
        *(.data*)
        *(.sdata*)
        *(.bss*)
        *(.sbss*)
        *(.comment)
        *(.eh_frame*)
    }
}

_stack_top = ORIGIN(RAM) + LENGTH(RAM);
