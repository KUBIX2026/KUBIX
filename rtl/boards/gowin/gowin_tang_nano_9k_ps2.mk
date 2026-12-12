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
# Archivo adicional con los pines ps2_clk_m y ps2_dat_m, según el cableado.
NANO9K_MOUSE_CST ?=
NANO9K_SOURCES = $(abspath $(COMM_OBJS))
NANO9K_PNR_CST = $(NANO9K_CST)
ifneq ($(strip $(NANO9K_MOUSE_CST)),)
NANO9K_PNR_CST = $(abspath $(NANO9K_BUILD_DIR)/kubix_mouse.cst)
$(NANO9K_PNR_CST): $(NANO9K_CST) $(NANO9K_MOUSE_CST)
	mkdir -p "$(@D)"
	{ cat "$<"; echo; cat "$(NANO9K_MOUSE_CST)"; } > "$@"
endif

.PHONY: build_tang_nano_9k_ps2 configure_tang_nano_9k_ps2

build_tang_nano_9k_ps2: $(COMM_OBJS) firmware.hex $(NANO9K_PNR_CST)
	mkdir -p "$(NANO9K_BUILD_DIR)"
	cp firmware.hex "$(NANO9K_BUILD_DIR)/firmware.hex"
	@mkdir -p "$(NANO9K_BUILD_DIR)/cores/hub75"
	@for file in $(LED_PANEL_MEM_FILES); do cp "$(LED_PANEL_DIR)/$$file" "$(NANO9K_BUILD_DIR)/cores/hub75/$$file"; done
	cd "$(NANO9K_BUILD_DIR)" && "$(NANO9K_YOSYS)" -Q -T -q -l $(NANO9K_TOP)_synth.log -p 'read_verilog $(NANO9K_SOURCES); synth_gowin -top $(NANO9K_TOP) -json $(NANO9K_TOP)_synth.json; check -assert'
	"$(NANO9K_NEXTPNR)" --device $(NANO9K_DEVICE) --top $(NANO9K_TOP) --json $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_synth.json --write $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.json --freq 27 --vopt family=$(NANO9K_FAMILY) --vopt cst="$(NANO9K_PNR_CST)" --seed 1 --report $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_report.json --log $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.log
	"$(NANO9K_PACK)" -d $(NANO9K_FAMILY) -o $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs $(NANO9K_BUILD_DIR)/$(NANO9K_TOP)_pnr.json

configure_tang_nano_9k_ps2: build_tang_nano_9k_ps2
	openFPGALoader --board tangnano9k --write-sram --bitstream $(NANO9K_BUILD_DIR)/$(NANO9K_TOP).fs
