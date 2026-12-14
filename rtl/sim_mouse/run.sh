#!/usr/bin/env bash
set -euo pipefail
build=$1
mode=$2
firmware=$(realpath ../firmware)
bench=$(realpath sim_mouse)
dir="$build/$mode"
mkdir -p "$dir/cores/hub75"
cp "$build/waiting.hex" "$dir/cores/hub75/waitin.hex"
cd "$dir"

args=("+$mode")
if [[ $mode == uart ]]; then
    cp "$bench/mouse_uart.c" program.c
else
    python3 "$bench/program.py" "$firmware/PROGRAMS/main.c" "$mode" > program.c
fi

# El linker de flash busca crt0_spiflash.o y wait_cycles.o en el directorio actual.
lib="$firmware/LIBFEMTORV32"
crt="$firmware/CRT"
cross=${CROSS:-riscv64-unknown-elf-}
flags=(-march=rv32i -mabi=ilp32 -O3 -fno-pic -fno-stack-protector
       -I"$firmware/PROGRAMS" -I"$lib" -I"$firmware/LIBFEMTOC" -Wa,-I,"$lib")
"${cross}gcc" "${flags[@]}" -c "$crt/crt0_spiflash.S" "$lib"/{wait_cycles.c,milliseconds.c,cycles_32.c,ps2_mouse.c,uart.S}
"${cross}gcc" "${flags[@]}" -nostartfiles -Wl,--no-relax -T"$crt/spiflash_testbench.ld" \
    crt0_spiflash.o program.c milliseconds.o cycles_32.o ps2_mouse.o uart.o -o program.elf
"${cross}objcopy" -O binary program.elf program.bin
{ echo @20000; od -An -v -tx1 program.bin; } > flash.hex

case "$mode" in
    current|basic|reset)
        queue=$("${cross}nm" program.elf | awk '$3=="key_queue" {print $1}')
        test -n "$queue" || { echo "Falta key_queue en el ELF"; exit 1; }
        args+=(+rigor "+queue=$queue")
        ;;
esac
"$build/obj/Vtest" "${args[@]}" | tee result.log
