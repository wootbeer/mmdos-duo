CC ?= cc
CFLAGS ?= -O2 -Wall
GAME = $(wildcard ../game/mm1/*.c) $(wildcard ../game/mm3/*.c)
rig: main.c cpu.c pc.c lift.c cpu.h pc.h ../game/x86.h $(GAME) $(wildcard ../game/*/*.h)
	$(CC) $(CFLAGS) -o $@ main.c cpu.c pc.c lift.c $(GAME)
clean:
	rm -f rig
