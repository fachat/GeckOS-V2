CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test clean
all: test_initsp initsp.bin initsp.data

initsp.o65: fixture.a65 ../../../arch/csa65/kernel/initsp.a65 ../../../kernel/env.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

%.data: %.o65
	$(RELOC65) -xd -o $@ $<

test_initsp: test_initsp.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_initsp.c ../../sim6502.c

test: all
	./test_initsp initsp.bin initsp.data

clean:
	rm -f test_initsp initsp.bin initsp.data initsp.o65
