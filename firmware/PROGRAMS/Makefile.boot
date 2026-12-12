# Makefile.boot: convierte un programa C en el .bin que se quema en la Flash
# de ARRANQUE del SoC KUBIX (camino B: la Flash es la memoria del procesador).
#
# PARA LOS GRUPOS -- uso:
#   make -f Makefile.boot PROG=mi_programa        # mi_programa.c -> mi_programa.bin
#   make -f Makefile.boot PROG=mi_programa hex    # ademas genera flash.hex (simulacion)
#   make -f Makefile.boot PROG=mi_programa clean  # borra lo generado
#
# El .bin resultante se quema en la Flash fisica en el OFFSET 0x20000
# (inicio de pagina; sin relleno). El CPU arranca leyendo desde ahi
# (0x00820000 = base de la Flash 0x00800000 + 0x20000).
#
# Requisitos:
#   - toolchain RISC-V:  riscv64-unknown-elf-gcc / -ld / -objcopy
#     (en Ubuntu/Mint:  sudo apt install gcc-riscv64-unknown-elf  o el SiFive)
#   - crt0_min.S y boot_min.ld (incluidos en esta carpeta)
#
# Como escribir el programa C:
#   - debe tener  int main(void)  como punto de entrada.
#   - baremetal: NO usa libc (printf, malloc...). Accede a los perifericos
#     por sus direcciones (ver include/peripheral_registers.h).
#   - ejemplo minimo en uart_boot.c.

# ---- programa a compilar (sin la extension .c) ----
PROG ?= uart_boot

# ---- toolchain RISC-V ----
CROSS   ?= riscv64-unknown-elf
CC      = $(CROSS)-gcc
LD      = $(CROSS)-ld
OBJCOPY = $(CROSS)-objcopy
OBJDUMP = $(CROSS)-objdump

# ---- flags (rv32i, baremetal, sin libc) ----
CFLAGS  = -O2 -march=rv32i -mabi=ilp32 -fno-pic -fno-stack-protector \
          -nostdlib -ffreestanding -w -Wl,--no-relax
LDFLAGS = -m elf32lriscv -b elf32-littleriscv --no-relax

# ---- piezas de arranque (comunes a todos los programas) ----
CRT0    = crt0_min.o
LDSCRIPT = boot_min.ld

# ---- offset en la Flash donde se quema (= RESET_ADDR - FLASH_BASE) ----
FLASH_OFFSET = 20000

# ============================================================
# regla principal: PROG.c -> PROG.bin
# ============================================================
all: $(PROG).bin

# compilar el crt0 (arranque minimo)
$(CRT0): crt0_min.S
	$(CC) -march=rv32i -mabi=ilp32 -c $< -o $@

# compilar el programa del usuario
$(PROG).o: $(PROG).c
	$(CC) $(CFLAGS) -c $< -o $@

# enlazar: crt0 + programa, con el linker de arranque (origen 0x820000)
$(PROG).elf: $(CRT0) $(PROG).o $(LDSCRIPT)
	$(LD) $(LDFLAGS) -T $(LDSCRIPT) $(CRT0) $(PROG).o -o $@

# binario plano: ESTO es lo que se quema en la Flash (en 0x$(FLASH_OFFSET))
$(PROG).bin: $(PROG).elf
	$(OBJCOPY) -O binary $< $@
	@echo ""
	@echo "LISTO: $(PROG).bin ($$(stat -c %s $(PROG).bin) bytes)"
	@echo "Quemar en la Flash en el offset 0x$(FLASH_OFFSET) (inicio de pagina)."

# ============================================================
# hex: genera flash.hex para la SIMULACION (modelo de Flash del bench)
# formato: @20000 + un byte hexadecimal por linea
# ============================================================
hex: $(PROG).bin
	@(echo "@$(FLASH_OFFSET)"; od -An -v -tx1 -w1 $(PROG).bin) > flash.hex
	@echo "flash.hex generado ($$(wc -l < flash.hex) lineas) para la simulacion."

# ============================================================
# list: desensamblado (para inspeccionar las instrucciones)
# ============================================================
list: $(PROG).elf
	$(OBJDUMP) -d $< | less

clean:
	rm -f $(CRT0) $(PROG).o $(PROG).elf $(PROG).bin flash.hex

.PHONY: all hex list clean
