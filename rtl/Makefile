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

# SPI-RAM (4 x APS6404L + SN74HCS138, núcleo de KUBIX2026/SPI_RAM sin cambios):
# es la RAM del procesador cuando SOC.v se compila con -DSPIRAM (Tang Nano 9K,
# ver boards/gowin/tang_nano_9k.mk). Sin -DSPIRAM estos módulos no se usan.
SPIRAM_DIR  = cores/spiram
SPIRAM_OBJS = acceso.v decodificacion.v direccionamiento.v escritura.v espera.v \
              inicializacion.v lectura.v pausa_cem.v reloj.v serial.v \
              spiram_ctrl.v vigilante_cem.v spiram_mem.v
COMM_OBJS += $(addprefix $(SPIRAM_DIR)/,$(SPIRAM_OBJS))
SPIRAM_SIM_MODELS = $(SPIRAM_DIR)/sim/aps6404l_modelo.v $(SPIRAM_DIR)/sim/sn74hcs138_modelo.v

OBJS += $(COMM_OBJS)

FLASH_OBJS  = $(COMM_OBJS)
# COMM_OBJS already includes the HUB75 sources, so nothing extra here.
SIM_OBJS    =
# Simulations use the generic bram model (no ICE_BREAKER), so the iCE40
# SPRAM wrapper (which needs the SB_SPRAM256KA primitive) is not needed.
SIM_DUT_OBJS = $(filter-out cores/spram/ice40up5k_spram.v,$(COMM_OBJS))

.PHONY: sim_quark sim_irq sim_quark_flash sim_spiram_mem sim_quark_flash_spiram sim_verilator sim_post_syn_quark sim_post_syn_quark_efx sim_ps2_mouse svg svg_flash configure led_panel_assets clean

# ---- Simulación -------------------------------------------------------------
sim_ps2_mouse: $(MOUSE_OBJS) $(MOUSE_DIR)/mouse_tb.v
	iverilog -g2012 -s mouse_tb -o "$(BUILD_DIR)/ps2_mouse/mouse_tb" $^
	vvp "$(BUILD_DIR)/ps2_mouse/mouse_tb"

sim_quark:
	mkdir -p "$(SIM_QUARK_BUILD_DIR)"
	iverilog -g2012 -DBENCH -s bench -o "$(SIM_QUARK_BUILD_DIR)/sim_quark" bench_quark.v $(SIM_DUT_OBJS)
	vvp "$(SIM_QUARK_BUILD_DIR)/sim_quark" +VCD=$(SIM_QUARK_BUILD_DIR)/bench.vcd
	$(GTKWAVE) "$(SIM_QUARK_BUILD_DIR)/bench.vcd"

sim_irq:
	rm -f a.out *.vcd
	iverilog -DBENCH  bench_quark_irq.v $(OBJS)
	vvp a.out
	gtkwave bench.vcd

sim_quark_flash:
	rm -f a.out *.vcd
	iverilog -g2012 -DBENCH -DSIM -DPASSTHROUGH_PLL -DBOARD_FREQ=27 -DCPU_FREQ=27 -o bench_quark_flash.out bench_quark_flash.v $(SIM_DUT_OBJS) $(SIM_OBJS)
	vvp bench_quark_flash.out
	gtkwave bench.vcd

# SPI-RAM: prueba del envoltorio spiram_mem con los modelos de las memorias.
# Termina con "PASS: spiram_mem ...".
sim_spiram_mem:
	iverilog -g2012 -s spiram_mem_TB -o spiram_mem_TB.out $(SPIRAM_DIR)/spiram_mem_TB.v $(addprefix $(SPIRAM_DIR)/,$(SPIRAM_OBJS)) $(SPIRAM_SIM_MODELS)
	vvp spiram_mem_TB.out

# SPI-RAM: SOC con -DSPIRAM arrancando desde la flash con spiram_test.c (pila y
# datos en la SPI-RAM). Termina con "PASS: SOC + flash de arranque + SPI-RAM".
# Para los juegos: generar flash.hex de main.c y correr
#   vvp bench_quark_flash_spiram.out +JUEGOS +CICLOS=16000000
sim_quark_flash_spiram:
	$(MAKE) -C ../firmware/PROGRAMS -f Makefile.boot PROG=spiram_test hex
	cp ../firmware/PROGRAMS/flash.hex flash.hex
	iverilog -g2012 -DBENCH -DSPIRAM -s bench_quark_flash_spiram -o bench_quark_flash_spiram.out bench_quark_flash_spiram.v $(SIM_DUT_OBJS) $(SPIRAM_SIM_MODELS)
	vvp bench_quark_flash_spiram.out

sim_verilator:
	verilator -CFLAGS '-I../libfemtorv32/ -DSTANDALONE_FEMTOELF' -DBENCH -DBOARD_FREQ=10 -DCPU_FREQ=10 -DPASSTHROUGH_PLL -Wno-fatal \
	--top-module SOC -cc -exe sim_main.cpp libfemtorv32/femto_elf.c SOC.v
	cd obj_dir; make -f VSOC.mk
	obj_dir/VSOC

## ---------------------
## post-synth simulation
## ---------------------
sim_post_syn_quark: $(OBJS)
	rm -f *vpp
	yosys -v3 -l synth.log -p ' synth_ecp5 -top $(TOP) -json $(TOP).json; write_verilog -attr2comment $(TOP)_synth.v' ${OBJS}
	iverilog -g2012 -DSYNTH -o $@_PS.vpp -s bench  bench_quark.v $(TOP)_synth.v $(ECP5_SIM_CELLS)
	vvp $@_PS.vpp
	gtkwave bench.vcd &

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
