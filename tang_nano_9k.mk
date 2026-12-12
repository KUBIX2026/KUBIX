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
NANO9K_YOSYS    ?= $(NANO9K_OPEN_BIN)/yosys
NANO9K_NEXTPNR  ?= $(NANO9K_OPEN_BIN)/nextpnr-himbaechel
NANO9K_PACK     ?= $(NANO9K_OPEN_BIN)/gowin_pack

NANO9K_TOP      = SOC
NANO9K_DEVICE   = GW1NR-LV9QN88PC6/I5
NANO9K_FAMILY   = GW1N-9C
NANO9K_CST      = $(abspath boards/gowin/kubix_tang_nano_9k.cst)
NANO9K_BUILD    ?= $(BUILD_DIR)/nano9k
NANO9K_SOURCES  = $(abspath $(COMM_OBJS))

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

NANO9K.synth: $(COMM_OBJS) firmware.hex $(NANO9K_CST)
	mkdir -p "$(NANO9K_BUILD)"
	cp firmware.hex "$(NANO9K_BUILD)/firmware.hex"
	@mkdir -p "$(NANO9K_BUILD)/cores/hub75"
	@for file in $(LED_PANEL_MEM_FILES); do cp "$(LED_PANEL_DIR)/$$file" "$(NANO9K_BUILD)/cores/hub75/$$file"; done
	cd "$(NANO9K_BUILD)" && "$(NANO9K_YOSYS)" -Q -T -q -l $(NANO9K_TOP)_synth.log -p 'read_verilog $(NANO9K_SIO_DEF) $(NANO9K_SOURCES); synth_gowin -top $(NANO9K_TOP) -json $(NANO9K_TOP)_synth.json; check -assert'
	"$(NANO9K_NEXTPNR)" --device $(NANO9K_DEVICE) --top $(NANO9K_TOP) --json $(NANO9K_BUILD)/$(NANO9K_TOP)_synth.json --write $(NANO9K_BUILD)/$(NANO9K_TOP)_pnr.json --freq 27 --vopt family=$(NANO9K_FAMILY) --vopt cst=$(NANO9K_CST) --seed 1 --report $(NANO9K_BUILD)/$(NANO9K_TOP)_report.json --log $(NANO9K_BUILD)/$(NANO9K_TOP)_pnr.log
	"$(NANO9K_PACK)" -d $(NANO9K_FAMILY) -o $(NANO9K_BUILD)/$(NANO9K_TOP).fs $(NANO9K_BUILD)/$(NANO9K_TOP)_pnr.json

# .show no abre GUI en nextpnr-himbaechel; se deja como alias de .synth.
NANO9K.show: NANO9K.synth

NANO9K.prog:
	openFPGALoader --board tangnano9k --write-sram --bitstream $(NANO9K_BUILD)/$(NANO9K_TOP).fs

# main.c -> main.spiflash.bin (linker testbench). El .bin resultante se graba
# en la flash con el grabador externo.
NANO9K.fw:
	$(MAKE) -C $(NANO9K_FW_DIR) BOARD=testbench $(NANO9K_FW_PROG).spiflash.bin

# TODO de una: bitstream (FPGA) a la placa.
NANO9K.all: NANO9K.synth NANO9K.prog

configure_tang_nano_9k: NANO9K.all
