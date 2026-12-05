# Linux, macOS, MSYS2/MinGW: make. Needs SDL2 (sdl2-config on the path).
CC ?= cc
CFLAGS ?= -O2 -Wall
PYTHON ?= python3
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS := $(shell sdl2-config --libs)
CORE = ../rig/machine.c ../rig/nocpu.c ../rig/exepack.c ../rig/pc.c ../rig/lift.c
GAMESRC = $(filter-out %/lifted.c,$(wildcard ../game/mm1/*.c) $(wildcard ../game/mm3/*.c))
OUT ?= mmdos-duo

$(OUT): main.c font8x16.h $(CORE) $(GAMESRC) $(wildcard ../game/*/*.h) ../game/x86.h ../rig/*.h ../tools/gen_lifted.py $(wildcard ../game/*/costs.txt)
	$(PYTHON) ../tools/gen_lifted.py mm1
	$(PYTHON) ../tools/gen_lifted.py mm3
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ main.c $(CORE) $(GAMESRC) ../game/mm1/lifted.c ../game/mm3/lifted.c $(SDL_LIBS) -lm
clean:
	rm -f $(OUT)
