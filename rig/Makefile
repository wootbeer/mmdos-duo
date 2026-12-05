CC ?= cc
CFLAGS ?= -O2 -Wall
rig: main.c cpu.c pc.c cpu.h pc.h
	$(CC) $(CFLAGS) -o $@ main.c cpu.c pc.c
clean:
	rm -f rig
