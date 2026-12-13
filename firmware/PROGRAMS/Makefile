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
