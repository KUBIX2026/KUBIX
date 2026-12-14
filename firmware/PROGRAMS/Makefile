include ../makefile.inc 

ALL_PROGRAMS= main.elf hub75.elf ./games/pong.elf ./games/roadFigthers.elf

all:
	@echo "Please specify target (progname.elf, progname.bin, progname.hex) or 'everything'"

everything: $(ALL_PROGRAMS)

.PHONY: eeprom
eeprom: include/i2_eeprom.h ../LIBFEMTORV32/HardwareConfig_bits.h $(RVGCC)
	$(RVGCC) $(RVCFLAGS) -x c -fsyntax-only $<

ifeq ($(BOARD),icebreaker)
ICEBREAKER_PMOD ?= i2c
ifeq ($(ICEBREAKER_PMOD),i2c)
main.o: RVCFLAGS += -DICEBREAKER_I2C
main.o: include/i2_eeprom.h ../LIBFEMTORV32/HardwareConfig_bits.h
endif
endif

# Audio I2S (Equipo I): ASSETS/SONIDOS/sonidos.txt -> include/i2s/sonidos.c y .h
# (efectos de tonos/ con sfx_tonos.py y remuestreo a 27 MHz / (32 * 53)).
.PHONY: sonidos
sonidos:
	python3 ../TOOLS/sfx_tonos.py ASSETS/SONIDOS/tonos
	python3 ../TOOLS/wav2sonidos.py ASSETS/SONIDOS/sonidos.txt -o include/i2s/sonidos
