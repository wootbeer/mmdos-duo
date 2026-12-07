CC ?= cc
CFLAGS ?= -O2 -Wall
PYTHON ?= python3
# the engine's machine (no SDL, no sound): the rig runs the games on it, with its 8086 interpreter
# (cpu.c) and checker (verify.c) on top
MACHINE = ../engine/cpu.c ../engine/clock.c ../engine/image.c ../engine/exepack.c ../engine/dos.c ../engine/ports.c ../engine/display/display.c ../engine/files.c ../engine/lift.c
GAMESRC = $(filter-out %/lifted.c,$(wildcard ../game/mm1/*.c) $(wildcard ../game/mm3/*.c)) $(wildcard ../game/shared/*.c)
OUT ?= rig

$(OUT): main.c cpu.c verify.c verify.h $(MACHINE) $(wildcard ../engine/*.h ../engine/display/*.h) ../game/x86.h $(wildcard ../game/*.h) $(GAMESRC) $(wildcard ../game/*/*.h) ../tools/gen_lifted.py $(wildcard ../game/*/costs.txt)
	$(PYTHON) ../tools/gen_lifted.py mm1
	$(PYTHON) ../tools/gen_lifted.py mm3
	$(CC) $(CFLAGS) -o $@ main.c cpu.c verify.c $(MACHINE) $(GAMESRC) ../game/mm1/lifted.c ../game/mm3/lifted.c
clean:
	rm -f rig
