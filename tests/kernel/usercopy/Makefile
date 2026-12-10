CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

ROOT = ../../..
XAFLAGS = -I$(ROOT) -R -bt 8192 -bz 128 -bd 768
ARCHS = c64 pet32k csa65 cbm8x96

.PHONY: all test clean
all: test_usercopy $(foreach a,$(ARCHS),$(a).bin)

c64.o65: fixture_flat.a65 $(ROOT)/kernel/usercopy.a65 $(ROOT)/arch/c64/kernel/kusercopy.a65
	$(XA) $(XAFLAGS) -I$(ROOT)/arch/c64 -o $@ fixture_flat.a65

pet32k.o65: fixture_flat.a65 $(ROOT)/kernel/usercopy.a65 $(ROOT)/arch/pet32k/kernel/kusercopy.a65
	$(XA) $(XAFLAGS) -I$(ROOT)/arch/pet32k -o $@ fixture_flat.a65

csa65.o65: fixture_csa65.a65 $(ROOT)/kernel/usercopy.a65 $(ROOT)/arch/csa65/kernel/kusercopy.a65
	$(XA) $(XAFLAGS) -I$(ROOT)/arch/csa65 -o $@ fixture_csa65.a65

cbm8x96.o65: fixture_cbm8x96.a65 $(ROOT)/kernel/usercopy.a65 $(ROOT)/arch/cbm8x96/kernel/kusercopy.a65
	$(XA) $(XAFLAGS) -I$(ROOT)/arch/cbm8x96 -o $@ fixture_cbm8x96.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

test_usercopy: test_usercopy.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_usercopy.c ../../sim6502.c

test: all
	./test_usercopy c64 c64.bin
	./test_usercopy pet32k pet32k.bin
	./test_usercopy csa65 csa65.bin
	./test_usercopy cbm8x96 cbm8x96.bin

clean:
	rm -f test_usercopy *.bin *.o65
