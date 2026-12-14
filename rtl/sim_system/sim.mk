SYS := $(BUILD_DIR)/sim_system
SYS_TB := sim_system/system.sv sim_mouse/tasks.svh sim_system/sim.mk
SYS_FW := ../firmware/LIBFEMTORV32
SYS_WAIT := $(MOUSE_SIM)/waiting.hex
YOSYS ?= yosys
SYS_VERILATOR ?= $(MOUSE_VERILATOR)
SYS_FLAGS := --binary --timing $(FST_FLAGS) -j 4 --top-module system_tb -Wno-fatal -Isim_mouse

.PHONY: sim sim_quark sim_quark_flash verilator sim_verilator sim_post_syn sim_post_syn_quark system-rtl system-post wave-system wave-post
sim sim_quark sim_quark_flash verilator sim_verilator: system-rtl
	$(call open_wave,$(SYS)/rtl/system.fst,sim_system/system.gtkw)
sim_post_syn sim_post_syn_quark: system-post
	$(call open_wave,$(SYS)/post/system.fst,sim_system/system.gtkw)

$(SYS)/flash.hex: sim_system/system.c sim_system/firmware.sh ../firmware/CRT/crt0_spiflash.S ../firmware/CRT/spiflash_testbench.ld $(wildcard $(SYS_FW)/*.h) $(addprefix $(SYS_FW)/,wait_cycles.c milliseconds.c cycles_32.c ps2_mouse.c uart.S)
	bash sim_system/firmware.sh $(SYS)

$(SYS)/flash.sv: bench_quark_flash.v
	mkdir -p $(@D)
	sed -n '/^module bench_spi_flash_model/,$$p' $< > $@

# El maestro SIO siempre conduce sc. Verilator no admite un inout inicializado.
$(SYS)/net.v: $(SIM_DUT_OBJS) $(SYS_WAIT) sim_system/sim.mk
	mkdir -p $(SYS)/cores/hub75
	cp $(SYS_WAIT) $(SYS)/cores/hub75/waitin.hex
	cd $(SYS) && "$(YOSYS)" -q -p 'read_verilog $(abspath $(SIM_DUT_OBJS)); hierarchy -check -top SOC; proc; tribuf; setattr -set keep 1 w:mem_addr w:mem_wdata w:mem_rdata w:wr w:rd; synth -top SOC -run coarse:fine; techmap; opt; abc -fast; clean; check -assert; write_verilog -noattr raw.v' > synth.log 2>&1 || { tail -30 synth.log; exit 1; }
	sed 's/^  inout sio_sc;/  output sio_sc;/' $(SYS)/raw.v > $@

$(SYS)/rtl/obj/Vsystem_tb: SOURCES = $(SIM_DUT_OBJS)
$(SYS)/post/obj/Vsystem_tb: SOURCES = $(SYS)/net.v sim_system/tbuf.v
$(SYS)/rtl/obj/Vsystem_tb: $(SIM_DUT_OBJS)
$(SYS)/post/obj/Vsystem_tb: $(SYS)/net.v sim_system/tbuf.v
$(SYS)/rtl/obj/Vsystem_tb $(SYS)/post/obj/Vsystem_tb: $(SYS_TB) $(SYS)/flash.sv
	mkdir -p $(@D)
	"$(SYS_VERILATOR)" $(SYS_FLAGS) --Mdir $(@D) sim_system/system.sv $(SYS)/flash.sv $(SOURCES) > $(@D)/../compile.log 2>&1 || { tail -30 $(@D)/../compile.log; exit 1; }

system-rtl system-post: system-%: $(SYS)/%/obj/Vsystem_tb $(SYS)/flash.hex $(SYS_WAIT)
	mkdir -p $(SYS)/$*/cores/hub75
	cp $(SYS_WAIT) $(SYS)/$*/cores/hub75/waitin.hex
	cp $(SYS)/flash.hex $(SYS)/$*/flash.hex
	cd $(SYS)/$* && bash -o pipefail -c './obj/Vsystem_tb 2>&1 | tee result.log'
	grep -q '^PASS SOC:' $(SYS)/$*/result.log

wave-system: system-rtl
	$(GTKWAVE) $(SYS)/rtl/system.fst sim_system/system.gtkw
wave-post: system-post
	$(GTKWAVE) $(SYS)/post/system.fst sim_system/system.gtkw
