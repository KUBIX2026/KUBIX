MOUSE_SIM := $(BUILD_DIR)/sim_mouse
MOUSE_CASES := current basic reset uart pong snake
MOUSE_CAD ?= $(firstword $(wildcard $(HOME)/gitPackages/digital-logic-design-tools/oss-cad-suite-*/bin/verilator))
MOUSE_VERILATOR ?= $(or $(MOUSE_CAD),verilator)
MOUSE_PYTHON ?= $(if $(shell /usr/bin/python3 -c "import PIL" 2>/dev/null && echo yes),/usr/bin/python3,python3)
MOUSE_EXE := $(MOUSE_SIM)/obj/Vtest

.PHONY: sim sim_mouse sim_mouse_all $(MOUSE_CASES) $(addprefix wave-,$(MOUSE_CASES))
sim_mouse: current
sim_mouse_all: $(MOUSE_CASES)

$(MOUSE_EXE): $(SIM_DUT_OBJS) sim_mouse/test.sv sim_mouse/tasks.svh sim_mouse/rigor.svh sim_mouse/sim.mk bench_quark_flash.v
	mkdir -p $(MOUSE_SIM)
	sed -n '/^module bench_spi_flash_model/,$$p' bench_quark_flash.v > $(MOUSE_SIM)/flash.sv
	"$(MOUSE_VERILATOR)" --binary --timing $(FST_FLAGS) -j 4 --top-module test -Wno-fatal -Isim_mouse --Mdir $(MOUSE_SIM)/obj sim_mouse/test.sv $(MOUSE_SIM)/flash.sv $(SIM_DUT_OBJS) > $(MOUSE_SIM)/compile.log 2>&1 || { tail -40 $(MOUSE_SIM)/compile.log; exit 1; }

$(MOUSE_SIM)/waiting.hex: ../firmware/PROGRAMS/ASSETS/waitingScreen.png ../firmware/TOOLS/img2hex.py
	mkdir -p $(MOUSE_SIM)
	$(MOUSE_PYTHON) ../firmware/TOOLS/img2hex.py -i $< -o $@ --hex -f rgb444

$(MOUSE_CASES): %: $(MOUSE_EXE) $(MOUSE_SIM)/waiting.hex
	bash sim_mouse/run.sh "$(abspath $(MOUSE_SIM))" "$@"
	$(call open_wave,$(MOUSE_SIM)/$@/mouse.fst,sim_mouse/mouse.gtkw)

$(addprefix wave-,$(MOUSE_CASES)): wave-%:
	@test -s $(MOUSE_SIM)/$*/mouse.fst || $(MAKE) GUI=0 $*
	$(GTKWAVE) $(MOUSE_SIM)/$*/mouse.fst sim_mouse/mouse.gtkw
