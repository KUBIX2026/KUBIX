########################################################
##  GOWIN - Tang Nano 9K (PS/2)
########################################################

NANO9K_OPEN_BIN ?= $(HOME)/gowin-open-tools/install/bin
NANO9K_YOSYS ?= $(NANO9K_OPEN_BIN)/yosys
NANO9K_NEXTPNR ?= $(NANO9K_OPEN_BIN)/nextpnr-himbaechel
NANO9K_PACK ?= $(NANO9K_OPEN_BIN)/gowin_pack
NANO9K_BUILD_DIR ?= $(BUILD_DIR)/nano9k_ps2
NANO9K_TOP = SOC
NANO9K_DEVICE = GW1NR-LV9QN88PC6/I5
NANO9K_FAMILY = GW1N-9C
NANO9K_CST = $(abspath boards/gowin/kubix_tang_nano_9k.cst)
NANO9K_SOURCES = $(abspath $(COMM_OBJS))
NANO9K_FW_DIR ?= ../firmware/PROGRAMS
NANO9K_FW_PROG ?= main
NANO9K_FW_BIN = $(NANO9K_FW_DIR)/$(NANO9K_FW_PROG).spiflash.bin
NANO9K_FW_OFFSET = 0x20000

.PHONY: build_tang_nano_9k_ps2 configure_tang_nano_9k_ps2 \
	compsoc socsram socflash compmain mainflash \
	subesoc-sram subesoc-flash subemain-flash

firmware.hex:
	python3 -c "print(('00000000\n')*4096, end='')" > firmware.hex

build_tang_nano_9k_ps2: $(COMM_OBJS) $(NANO9K_CST)
	mkdir -p "$(NANO9K_BUILD_DIR)"
	"$(NANO9K_YOSYS)" -Q -T -q -l "$(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_synth.log" -p 'read_verilog $(NANO9K_SOURCES); synth_gowin -top $(NANO9K_TOP) -json $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_synth.json; check -assert'
	"$(NANO9K_NEXTPNR)" --device $(NANO9K_DEVICE) --top $(NANO9K_TOP) --json $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_synth.json --write $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.json --freq 27 --vopt family=$(NANO9K_FAMILY) --vopt cst=$(NANO9K_CST) --seed 1 --report $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_report.json --log $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.log
	"$(NANO9K_PACK)" -d $(NANO9K_FAMILY) -o $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.json

compsoc: build_tang_nano_9k_ps2

socsram: compsoc
	openFPGALoader --board tangnano9k --write-sram --bitstream $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs

socflash: compsoc
	openFPGALoader --board tangnano9k -f --bitstream $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs

compmain:
	$(MAKE) -C "$(NANO9K_FW_DIR)" BOARD=testbench "$(NANO9K_FW_PROG).spiflash.bin"

mainflash: compmain
	openFPGALoader --board tangnano9k -f -o $(NANO9K_FW_OFFSET) --external-flash "$(NANO9K_FW_BIN)"

subesoc-sram:
	@test -f "$(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs" || { echo "Falta el bitstream; ejecuta make compsoc primero." >&2; exit 1; }
	openFPGALoader --board tangnano9k --write-sram --bitstream "$(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs"

subesoc-flash:
	@test -f "$(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs" || { echo "Falta el bitstream; ejecuta make compsoc primero." >&2; exit 1; }
	openFPGALoader --board tangnano9k -f --bitstream "$(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs"

subemain-flash:
	@test -f "$(NANO9K_FW_BIN)" || { echo "Falta la imagen de main; ejecuta make compmain primero." >&2; exit 1; }
	openFPGALoader --board tangnano9k -f -o $(NANO9K_FW_OFFSET) --external-flash "$(NANO9K_FW_BIN)"

configure_tang_nano_9k_ps2: build_tang_nano_9k_ps2
	openFPGALoader --board tangnano9k --write-sram --bitstream $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs
