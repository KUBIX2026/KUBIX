# ==========================================================================
#  Makefile principal
#  Los targets de cada board están en boards/*.mk (se incluyen automáticamente)
#  Uso: make <target>
# ==========================================================================

all: sim_quark

EFINITY_HOME   ?= /opt/efinity/2023.2
EFXPT_HOME      = $(EFINITY_HOME)/pt
GOWIN_OPEN_BIN ?=
OSS_CAD_BIN    ?=
ALTERA_BIN     ?=

tool_path = $(if $(1),$(1)/)$(2)

# ---- Proyecto ---------------------------------------------------------------
TARGET     = SOC
TOP        = SOC
TCL_SCRIPT = auto_generated.tcl

BUILD_DIR           ?= build
SIM_QUARK_BUILD_DIR ?= $(BUILD_DIR)/sim_quark
GTKWAVE             ?= gtkwave
GUI ?= $(if $(or $(DISPLAY),$(WAYLAND_DISPLAY)),1,0)
open_wave = $(if $(filter 1,$(GUI)),$(GTKWAVE) "$(1)" "$(2)",echo "Traza guardada en $(1)")
FST_FLAGS = --trace-fst $(if $(wildcard $(CONDA_PREFIX)/include/lz4.h),-CFLAGS "-idirafter $(CONDA_PREFIX)/include" -LDFLAGS "-L$(CONDA_PREFIX)/lib")

# ---- Librerías de simulación -----------------------------------------------
ECP5_SIM_CELLS  = $(shell yosys-config --datdir/ecp5/cells_sim.v)
ECP5_SIM_CELLS += $(shell yosys-config --datdir/ecp5/cells_bb.v)
ICE40_SIM_CELLS = $(shell yosys-config --datdir/ice40/cells_sim.v)
EFINIX_SIM_CELLS = sim_models_efx/efx_ff.v sim_models_efx/efx_dpram_5k.v sim_models_efx/efx_ram_5k.v sim_models_efx/efx_lut4.v sim_models_efx/efx_add.v sim_models_efx/efx_gbufce.v

# ---- Fuentes comunes --------------------------------------------------------
# Sólo los periféricos usados por SOC.v: CPU, UART, HUB75, RAM y SPI flash.
COMM_OBJS += cores/cpu/femtorv32_quark_un_irq.v
COMM_OBJS += cores/uart/perip_uart.v
COMM_OBJS += cores/uart/uart.v
COMM_OBJS += cores/bram/bram.v

LED_PANEL_DIR  = cores/hub75/
LED_PANEL_OBJS = delay_unit.v hub75.v panel_memory.v panel_pwm.v scan_counter.v
COMM_OBJS += $(addprefix $(LED_PANEL_DIR)/,$(LED_PANEL_OBJS))
LED_PANEL_MEM_FILES ?= waitingScreen.hex
PANEL_ASSETS_DIR     = ../firmware/PROGRAMS/ASSETS
PANEL_WAITING_HEX    = $(LED_PANEL_DIR)waitingScreen.hex

COMM_OBJS += SOC.v
# Flash de arranque: MappedSPIFlash (flash interna de la placa)
COMM_OBJS += cores/spi_flash/MappedSPIFlash.v
COMM_OBJS += cores/spram/ice40up5k_spram.v


NES_DIR = cores/nes
NES_OBJS += nes_bit_counter.v nes_driver.v nes_fsm.v nes_notify.v nes_shift_reg.v nes_timer.v perip_nes.v poll_timer.v
COMM_OBJS += $(addprefix $(NES_DIR)/,$(NES_OBJS))

PS2_DIR = cores/ps2
PS2_OBJS  = perip_ps2.v
PS2_OBJS += PS2_flujo_verilog/PS2_FLUJO.v PS2_flujo_verilog/controlPS2_FLUJO.v PS2_flujo_verilog/datapathPS2_FLUJO.v
PS2_OBJS += Recepcion_verilog/RX_PS2.v Recepcion_verilog/controlRX_PS2.v Recepcion_verilog/datapathRX_PS2.v
PS2_OBJS += Recepcion_verilog/TIMEOUT_PS2.v Recepcion_verilog/controlTIMEOUT_PS2.v Recepcion_verilog/datapathTIMEOUT_PS2.v
PS2_OBJS += IdentificarTrama_verilog/ID_trama.v
COMM_OBJS += $(addprefix $(PS2_DIR)/,$(PS2_OBJS))

# Multijugador SIO: manda el NES y el teclado a la otra consola (0x004B0000)
SIO_DIR  = cores/sio
SIO_OBJS = sio_timing.v sio_ctrl.v sio_tx.v sio_count.v sio_rx.v sio_top.v perip_sio.v
COMM_OBJS += $(addprefix $(SIO_DIR)/,$(SIO_OBJS))

MOUSE_DIR = cores/ps2_mouse
MOUSE_CORE_SOURCES = $(sort $(wildcard $(MOUSE_DIR)/TOP/*.v $(MOUSE_DIR)/TOP/*/*.v))
MOUSE_GENERATED_RTL = $(BUILD_DIR)/ps2_mouse/mouse_rtl.v
MOUSE_OBJS = $(MOUSE_GENERATED_RTL) $(MOUSE_DIR)/peripheral_ps2_mouse_mmio.v
COMM_OBJS += $(MOUSE_OBJS)

# I2C e I2S van siempre en el SoC (direcciones 0x0045 y 0x0046).
I2C_SOURCES = cores/I2C/perip_i2c.v cores/I2C/peripheral_i2c.v cores/I2C/i2c_master_core.v
COMM_OBJS += $(I2C_SOURCES)
I2S_OBJS = perip_i2s.v ctrl_i2s.v div_i2s.v fifo_i2s.v shr_i2s.v slot_i2s.v
COMM_OBJS += $(addprefix cores/i2s/,$(I2S_OBJS))

$(MOUSE_GENERATED_RTL): $(MOUSE_CORE_SOURCES) $(MOUSE_DIR)/peripheral_ps2_mouse.v $(MOUSE_DIR)/prepare_soc_sources.py
	python3 $(MOUSE_DIR)/prepare_soc_sources.py $@

# ---- MAX7219 ---------------------------------------------------------------
MAX7219_DIR = cores/max7219
MAX7219_OBJS = TX_SPI.v SECUENCIADOR.v BIT_TICK_GEN.v peripheral_max7219.v
COMM_OBJS += $(addprefix $(MAX7219_DIR)/,$(MAX7219_OBJS))

OBJS += $(COMM_OBJS)

FLASH_OBJS  = $(COMM_OBJS)
# COMM_OBJS already includes the HUB75 sources, so nothing extra here.
SIM_OBJS    =
# Simulations use the generic bram model (no ICE_BREAKER), so the iCE40
# SPRAM wrapper (which needs the SB_SPRAM256KA primitive) is not needed.
SIM_DUT_OBJS = $(filter-out cores/spram/ice40up5k_spram.v,$(COMM_OBJS))

.PHONY: sim_quark sim_irq sim_quark_flash sim_audio sim_verilator sim_post_syn_quark sim_post_syn_quark_efx svg svg_flash configure led_panel_assets clean

# ---- Simulación -------------------------------------------------------------
include sim_mouse/sim.mk

include sim_system/sim.mk
sim_irq: sim_mouse

# Audio I2S (Equipo I): SoC + flash + firmware/PROGRAMS/audio_test.c.
# Comprueba lecturas y escrituras de perip_i2s, el costo de audio_servicio(),
# la deteccion de huecos y que SONIDO_beep sale completo por los pines I2S.
SIM_AUDIO_BUILD_DIR ?= $(BUILD_DIR)/sim_audio
$(SIM_AUDIO_BUILD_DIR)/obj/Vbench_audio: bench_audio.v $(SYS)/flash.sv $(SIM_DUT_OBJS) Makefile
	mkdir -p $(@D)
	"$(SYS_VERILATOR)" $(subst system_tb,bench_audio,$(SYS_FLAGS)) --Mdir $(@D) bench_audio.v $(SYS)/flash.sv $(SIM_DUT_OBJS) > $(@D)/../compile.log 2>&1 || { tail -30 $(@D)/../compile.log; exit 1; }

sim_audio: $(SIM_AUDIO_BUILD_DIR)/obj/Vbench_audio $(SYS_WAIT)
	bash sim_system/firmware.sh "$(SIM_AUDIO_BUILD_DIR)" audio
	mkdir -p "$(SIM_AUDIO_BUILD_DIR)/cores/hub75"
	cp $(SYS_WAIT) "$(SIM_AUDIO_BUILD_DIR)/cores/hub75/waitin.hex"
	cd "$(SIM_AUDIO_BUILD_DIR)" && bash -o pipefail -c './obj/Vbench_audio 2>&1 | tee sim_audio.log'
	python3 check_audio.py "$(SIM_AUDIO_BUILD_DIR)" ../firmware/PROGRAMS/include/i2s/sonidos.c
	$(call open_wave,$(SIM_AUDIO_BUILD_DIR)/audio.fst,sim_system/audio.gtkw)

sim_post_syn_quark_efx: $(OBJS)
	rm -f *vpp *.vcd
	yosys -v3 -l synth.log -p ' synth_efinix -top SOC -json $(TOP).json; write_verilog -attr2comment $(TOP)_synth.v' ${OBJS}
	iverilog -DSYNTH -o $@_PS.vpp -s $(TARGET)_TB $(TARGET)_TB.v $(TOP)_synth.v $(EFINIX_SIM_CELLS)
	vvp $@_PS.vpp
	gtkwave $(TARGET)_TB.vcd

# ---- Esquemáticos -----------------------------------------------------------
svg: $(OBJS)
	yosys -p "prep -top ${TARGET}; write_json ${TARGET}.json" -DPASSTHROUGH_PLL -DBOARD_FREQ=27 -DCPU_FREQ=27  ${OBJS}
	netlist2svg ${TARGET}.json -o ${TARGET}.svg
	yosys -p "prep -top ${TARGET} -flatten; write_json ${TARGET}_flat.json" ${OBJS}
	netlist2svg ${TARGET}_flat.json -o ${TARGET}_flat.svg

svg_flash: $(FLASH_OBJS)
	yosys -p "prep -top ${TARGET}; write_json ${TARGET}.json" -DPASSTHROUGH_PLL -DBOARD_FREQ=27 -DCPU_FREQ=27  ${FLASH_OBJS}
	netlistsvg ${TARGET}.json -o ${TARGET}_flash.svg
	yosys -p "prep -top ${TARGET} -flatten; write_json ${TARGET}_flat.json" ${FLASH_OBJS}
	netlistsvg ${TARGET}_flat.json -o ${TARGET}_flat_flash.svg

.PHONY: eeprom
eeprom: $(BUILD_DIR)/eeprom/perip_i2c.json
	$(MAKE) -C ../firmware/PROGRAMS eeprom

$(BUILD_DIR)/eeprom/perip_i2c.json: $(I2C_SOURCES)
	mkdir -p "$(@D)"
	yosys -Q -T -q -p 'read_verilog $^; synth_gowin -top perip_i2c; check -assert; write_json "$@"'

# ---- Genérico ---------------------------------------------------------------
# configure se define en boards/gowin/gowin_tang_nano_20k.mk
# Los .hex del panel se leen desde cores/hub75; se copian/generan aquí para
# que la compilación funcione también en un clon limpio (los *.hex están
# ignorados por git).
led_panel_assets: $(PANEL_WAITING_HEX)

$(PANEL_WAITING_HEX): $(PANEL_ASSETS_DIR)/waitingScreen.hex
	cp $< $@

# Si el .hex intermedio no existe, se regenera a partir del PNG original.
$(PANEL_ASSETS_DIR)/waitingScreen.hex:
	python3 ../firmware/TOOLS/img2hex.py -i $(PANEL_ASSETS_DIR)/waitingScreen.png -o $@ --hex -f rgb444

clean: clean_efinix_flash clean_efinix clean_gowin
	rm -rf impl obj_dir *svg a.out *.vcd *.json *.bit build

# ---- Targets de cada board --------------------------------------------------
include $(wildcard boards/*/*.mk)
