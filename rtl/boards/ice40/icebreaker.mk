##########################
#    ICEBREAKER
##########################
# I2C e I2S comparten PMOD2 y la ventana MMIO 0x00460000.
ICEBREAKER_PMOD ?= i2c
ICEBREAKER_COMMON = $(filter-out $(MOUSE_OBJS),$(OBJS))
ifeq ($(ICEBREAKER_PMOD),i2c)
ICEBREAKER_DEFS = -DICE_BREAKER -DICEBREAKER_I2C
ICEBREAKER_SRC = $(ICEBREAKER_COMMON) cores/I2C/perip_i2c.v cores/I2C/peripheral_i2c.v cores/I2C/i2c_master_core.v
else ifeq ($(ICEBREAKER_PMOD),i2s)
ICEBREAKER_DEFS = -DICE_BREAKER -DICEBREAKER_I2S
ICEBREAKER_I2S = perip_i2s.v ctrl_i2s.v div_i2s.v fifo_i2s.v shr_i2s.v slot_i2s.v
ICEBREAKER_SRC = $(filter-out cores/nes/%,$(ICEBREAKER_COMMON)) $(addprefix cores/i2s/,$(ICEBREAKER_I2S))
else
$(error ICEBREAKER_PMOD debe ser i2c o i2s)
endif

ICEBREAKER_PCF = $(BUILD_DIR)/icebreaker/$(ICEBREAKER_PMOD).pcf
$(ICEBREAKER_PCF): boards/ice40/SOC_icebreaker.pcf boards/ice40/$(ICEBREAKER_PMOD).pcf
	mkdir -p $(@D)
	cat $^ > $@

YOSYS_ICEBREAKER_OPT ?= $(ICEBREAKER_DEFS) -q -p 'verilog_defaults -push; verilog_defaults -add -defer; read_verilog $(ICEBREAKER_SRC); verilog_defaults -pop; attrmap -tocase keep -imap keep="true" keep=1 -imap keep="false" keep=0 -remove keep=0; synth_ice40 -dsp -top $(TOP); write_json $(TOP).json'
NEXTPNR_ICEBREAKER_OPT ?= --json $(TOP).json --pcf $(ICEBREAKER_PCF) --asc icebreaker.asc --up5k --package sg48 --freq 12 --seed 1

ICEBREAKER: ICEBREAKER.synth
	iceprog -d i:0x0403:0x6010 icebreaker.bin

ICEBREAKER.synth: $(ICEBREAKER_PCF)
	yosys -l icebreaker.rpt $(YOSYS_ICEBREAKER_OPT)
	nextpnr-ice40 $(NEXTPNR_ICEBREAKER_OPT)
	icetime -p $(ICEBREAKER_PCF) -P sg48 -r icebreaker.timings -d up5k -t icebreaker.asc
	icepack -s icebreaker.asc icebreaker.bin

ICEBREAKER.show: $(ICEBREAKER_PCF)
	yosys -l icebreaker.rpt $(YOSYS_ICEBREAKER_OPT)
	nextpnr-ice40 $(NEXTPNR_ICEBREAKER_OPT) --gui

ICEBREAKER.prog:
	iceprog -d i:0x0403:0x6010 icebreaker.bin

ICEBREAKER.lint:
	verilator $(ICEBREAKER_DEFS) -DBENCH_OR_LINT -DBENCH --lint-only --top-module $(TOP) \
	          -IRTL -IRTL/PROCESSOR -IRTL/DEVICES -IRTL/PLL $(filter-out cores/bram/bram.v,$(ICEBREAKER_SRC))

# ---- Firmware RISC-V (va en la SPI flash, offset 0x20000) -------------------
# SOC.v arranca desde SPI_FLASH_BASE + FLASH_CODE_OFFSET = 0x00800000 + 0x20000.
# El Makefile del firmware graba con `iceprog -o 128k` (= 0x20000) cuando
# BOARD=icebreaker, usando el linker script CRT/spiflash_icebreaker.ld.
ICEBREAKER_FW_DIR  ?= ../firmware/PROGRAMS
ICEBREAKER_FW_PROG ?= main

ICEBREAKER.fw:
	$(MAKE) -C $(ICEBREAKER_FW_DIR) BOARD=icebreaker ICEBREAKER_PMOD=$(ICEBREAKER_PMOD) -W $(ICEBREAKER_FW_PROG).c $(ICEBREAKER_FW_PROG).prog

# ---- TODO de una: bitstream (FPGA) + firmware (CPU), ambos a la placa -------
# Sintetiza y graba el bitstream, luego compila y graba el firmware en flash.
ICEBREAKER.all: ICEBREAKER
	$(MAKE) ICEBREAKER.fw

configure_icebreaker: ICEBREAKER
