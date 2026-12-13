########################################################
##  GOWIN - Tang Nano 9K
##  Mismo estilo de targets que boards/ice40/icebreaker.mk,
##  pero con las herramientas Gowin (yosys / nextpnr-himbaechel / gowin_pack).
##
##  Targets:
##    NANO9K.synth  -> sintetiza + rutea + empaqueta el bitstream (.fs)
##    NANO9K.prog   -> sube el bitstream a la FPGA (openFPGALoader)
##    NANO9K.show   -> igual que .synth (sin GUI; placeholder de compatibilidad)
##    NANO9K.fw     -> compila el firmware RISC-V a .bin (NO graba la flash)
##    NANO9K.all    -> .synth + .prog
##    configure_tang_nano_9k -> alias de NANO9K.all
########################################################

NANO9K_OPEN_BIN ?= $(HOME)/gowin-open-tools/install/bin
ifeq ($(wildcard $(NANO9K_OPEN_BIN)/yosys),)
NANO9K_YOSYS    ?= $(shell command -v yosys)
NANO9K_NEXTPNR  ?= $(shell command -v nextpnr-himbaechel)
NANO9K_PACK     ?= $(shell command -v gowin_pack)
else
NANO9K_YOSYS    ?= $(NANO9K_OPEN_BIN)/yosys
NANO9K_NEXTPNR  ?= $(NANO9K_OPEN_BIN)/nextpnr-himbaechel
NANO9K_PACK     ?= $(NANO9K_OPEN_BIN)/gowin_pack
endif

NANO9K_TOP      = SOC
NANO9K_DEVICE   = GW1NR-LV9QN88PC6/I5
NANO9K_FAMILY   = GW1N-9C
SPIRAM          ?= 0
NANO9K_CST      = $(abspath boards/gowin/kubix_tang_nano_9k$(if $(filter 1,$(SPIRAM)),_spiram,).cst)
NANO9K_BUILD    ?= $(BUILD_DIR)/nano9k
NANO9K_SOURCES  = $(abspath $(COMM_OBJS))
# Por defecto la RAM es la BRAM de 8 KB: la consola arranca sin modulo externo.
#   make NANO9K.synth SPIRAM=1   -> la RAM pasa a ser la SPI-RAM (cores/spiram),
# con los pines de kubix_tang_nano_9k_spiram.cst.
NANO9K_DEFINES  ?= $(if $(filter 1,$(SPIRAM)),-DSPIRAM,)

# Multijugador SIO: una consola es maestro y la otra esclavo.
#   make NANO9K.synth                  -> maestro (por defecto)
#   make NANO9K.synth SIO_ROL=esclavo  -> esclavo
SIO_ROL        ?= maestro
NANO9K_SIO_DEF  = $(if $(filter esclavo,$(SIO_ROL)),-DSIO_ESCLAVO,)

# ---- Firmware RISC-V (va en la SPI flash, offset 0x20000) -------------------
# SOC.v arranca desde SPI_FLASH_BASE + FLASH_CODE_OFFSET = 0x00800000 + 0x20000.
# Para la Nano 9K se usa el linker CRT/spiflash_testbench.ld (BOARD=testbench).
# El .bin se graba en la flash con el grabador externo (Arduino), no desde aqui.
NANO9K_FW_DIR   ?= ../firmware/PROGRAMS
NANO9K_FW_PROG  ?= main

.PHONY: NANO9K NANO9K.synth NANO9K.prog NANO9K.show NANO9K.fw NANO9K.all \
        configure_tang_nano_9k

NANO9K: NANO9K.synth NANO9K.prog

NANO9K.synth:
	"$(NANO9K_YOSYS)" -l SOC_synth.log -p 'read_verilog $(NANO9K_SIO_DEF) $(NANO9K_DEFINES) $(OBJS); synth_gowin -noabc9 -top $(NANO9K_TOP) -json SOC.json'
	"$(NANO9K_NEXTPNR)" --device $(NANO9K_DEVICE) --json SOC.json --write SOC_pnr.json --freq 27 --vopt family=$(NANO9K_FAMILY) --vopt cst=$(NANO9K_CST) --seed 1
	"$(NANO9K_PACK)" -d $(NANO9K_FAMILY) -o SOC.fs SOC_pnr.json

# .show no abre GUI en nextpnr-himbaechel; se deja como alias de .synth.
NANO9K.show: NANO9K.synth

NANO9K.prog:
	openFPGALoader --board tangnano9k --write-sram --bitstream SOC.fs

# main.c -> main.spiflash.bin (linker testbench). El .bin resultante se graba
# en la flash con el grabador externo.
NANO9K.fw:
	$(MAKE) -C $(NANO9K_FW_DIR) BOARD=testbench $(NANO9K_FW_PROG).spiflash.bin

# TODO de una: bitstream (FPGA) a la placa.
NANO9K.all: NANO9K.synth NANO9K.prog

configure_tang_nano_9k: NANO9K.all
