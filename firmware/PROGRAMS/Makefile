include ../makefile.inc 

ALL_PROGRAMS= main.elf hub75.elf ./games/pong.elf ./games/roadFigthers.elf

# main.c includes the game implementations directly. Keep the firmware object
# up to date when a game or its assets change.
MAIN_SOURCES= main.c assets.c assets.h menu_assets.h tetris_assets.h si_assets.h \
              include/hub75.h include/text.h include/M5STACK.h include/max7219.h games/pong.c games/pong.h \
              games/roadFigthers.c games/roadFigthers.h games/snake.c games/snake.h \
              games/spaceInvaders.c games/spaceInvaders.h games/tetris.c \
              games/tetris_logic.c games/tetris_logic.h

main.o: $(MAIN_SOURCES)

all:
	@echo "Please specify target (progname.elf, progname.bin, progname.hex) or 'everything'"

everything: $(ALL_PROGRAMS)

ifeq ($(BOARD),icebreaker)
ICEBREAKER_PMOD ?= i2c
ifeq ($(ICEBREAKER_PMOD),i2c)
main.o: RVCFLAGS += -DICEBREAKER_I2C
main.o: include/i2_eeprom.h ../LIBFEMTORV32/HardwareConfig_bits.h
endif
endif
