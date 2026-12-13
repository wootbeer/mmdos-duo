# Linux, macOS, MSYS2/MinGW: make (here, or make -C platform). Needs SDL2 (sdl2-config on the path).
CC ?= cc
CFLAGS ?= -O2 -Wall
PYTHON ?= python3
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS := $(shell sdl2-config --libs)
ENGINE = $(wildcard ../engine/*.c) $(wildcard ../engine/display/*.c) $(wildcard ../engine/audio/*.c)
PLATFORM = main.c render.c gl_api.c sound.c menu.c
GAMESRC = $(filter-out %/lifted.c,$(wildcard ../game/mm1/*.c) $(wildcard ../game/mm3/*.c)) $(wildcard ../game/shared/*.c)
OUT ?= mmdos-duo
VERSION := $(shell cat ../VERSION)

$(OUT): $(PLATFORM) platform.h gl_api.h screen_filters.h font8x16.h $(ENGINE) $(wildcard ../engine/*.h ../engine/display/*.h ../engine/audio/*.h ../engine/audio/vendor/*) $(GAMESRC) $(wildcard ../game/*/*.h) ../game/x86.h ../tools/gen_lifted.py $(wildcard ../game/*/costs.txt)
	$(PYTHON) ../tools/gen_lifted.py mm1
	$(PYTHON) ../tools/gen_lifted.py mm3
	$(CC) $(CFLAGS) -DMMDOS_VERSION='"$(VERSION)"' -pthread $(SDL_CFLAGS) -o $@ $(PLATFORM) $(ENGINE) $(GAMESRC) ../game/mm1/lifted.c ../game/mm3/lifted.c $(SDL_LIBS) -lm -pthread
clean:
	rm -f $(OUT)
