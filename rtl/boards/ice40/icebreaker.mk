##########################
#    ICEBREAKER
##########################
# Multijugador SIO: SIO_ROL=maestro (por defecto) o SIO_ROL=esclavo
SIO_ROL ?= maestro
SIO_DEF  = $(if $(filter esclavo,$(SIO_ROL)),-DSIO_ESCLAVO,)
YOSYS_ICEBREAKER_OPT ?= -DICE_BREAKER $(SIO_DEF) -q -p 'verilog_defaults -push; verilog_defaults -add -defer; read_verilog $(OBJS); verilog_defaults -pop; attrmap -tocase keep -imap keep="true" keep=1 -imap keep="false" keep=0 -remove keep=0; synth_ice40 -dsp -top $(TOP); write_json $(TOP).json'
NEXTPNR_ICEBREAKER_OPT ?= --json $(TOP).json --pcf boards/ice40/SOC_icebreaker.pcf --asc icebreaker.asc --up5k --package sg48 --timing-allow-fail --seed 1

ICEBREAKER: ICEBREAKER.synth ICEBREAKER.prog

ICEBREAKER.synth:
	yosys -l icebreaker.rpt $(YOSYS_ICEBREAKER_OPT)
	nextpnr-ice40 $(NEXTPNR_ICEBREAKER_OPT)
	icetime -p boards/ice40/SOC_icebreaker.pcf -P sg48 -r icebreaker.timings -d up5k -t icebreaker.asc
	icepack -s icebreaker.asc icebreaker.bin

ICEBREAKER.show:
	yosys -l icebreaker.rpt $(YOSYS_ICEBREAKER_OPT)
	nextpnr-ice40 $(NEXTPNR_ICEBREAKER_OPT) --gui

ICEBREAKER.prog:
	iceprog -d i:0x0403:0x6010 icebreaker.bin

ICEBREAKER.lint:
	verilator -DICE_BREAKER -DBENCH --lint-only --top-module $(TOP) \
	          -IRTL -IRTL/PROCESSOR -IRTL/DEVICES -IRTL/PLL $(OBJS)

# ---- Firmware RISC-V (va en la SPI flash, offset 0x20000) -------------------
# SOC.v arranca desde SPI_FLASH_BASE + FLASH_CODE_OFFSET = 0x00800000 + 0x20000.
# El Makefile del firmware graba con `iceprog -o 128k` (= 0x20000) cuando
# BOARD=icebreaker, usando el linker script CRT/spiflash_icebreaker.ld.
ICEBREAKER_FW_DIR  ?= ../firmware/PROGRAMS
# main.c -> main.prog
ICEBREAKER_FW_PROG ?= main

ICEBREAKER.fw:
	$(MAKE) -C $(ICEBREAKER_FW_DIR) BOARD=icebreaker $(ICEBREAKER_FW_PROG).prog

# ---- TODO de una: bitstream (FPGA) + firmware (CPU), ambos a la placa -------
# Sintetiza y graba el bitstream, luego compila y graba el firmware en flash.
ICEBREAKER.all: ICEBREAKER.synth ICEBREAKER.prog ICEBREAKER.fw

configure_icebreaker: ICEBREAKER
