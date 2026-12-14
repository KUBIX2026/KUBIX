#!/usr/bin/env bash
set -euo pipefail
firmware=$(realpath ../firmware)
mkdir -p "$1"
cp "sim_system/${2:-system}.c" "$1/program.c"
cd "$1"
lib="$firmware/LIBFEMTORV32"
crt="$firmware/CRT"
cross=${CROSS:-riscv64-unknown-elf-}
extra=()
if [[ ${2:-} == audio ]]; then
    extra=(-DSIMULACION -fno-builtin "$lib/virtual_io.c" "$firmware"/LIBFEMTOC/{print,printf}.c)
fi
flags=(-march=rv32i -mabi=ilp32 -O3 -fno-pic -fno-stack-protector
       -I"$firmware/PROGRAMS" -I"$lib" -I"$firmware/LIBFEMTOC" -Wa,-I,"$lib")
"${cross}gcc" "${flags[@]}" -c "$crt/crt0_spiflash.S" "$lib"/{wait_cycles.c,milliseconds.c,cycles_32.c,ps2_mouse.c,uart.S}
"${cross}gcc" "${flags[@]}" -nostartfiles -Wl,--no-relax -T"$crt/spiflash_testbench.ld" \
    crt0_spiflash.o program.c "${extra[@]}" milliseconds.o cycles_32.o ps2_mouse.o uart.o -o program.elf
"${cross}objcopy" -O binary program.elf program.bin
{ echo @20000; od -An -v -tx1 program.bin; } > flash.hex
