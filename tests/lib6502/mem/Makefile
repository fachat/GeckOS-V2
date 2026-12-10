CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test check-simulator clean
all: test_mem fixed.bin grow.bin fixed.data grow.data

fixed.o65: fixture.a65 ../../../lib6502/libmem.a65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -o $@ fixture.a65

grow.o65: fixture.a65 ../../../lib6502/libmem.a65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -DLIBMEM_ALLOC_SBRK -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

%.data: %.o65
	$(RELOC65) -xd -o $@ $<

test_mem: test_mem.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_mem.c ../../sim6502.c

sim6502_test: ../../sim6502_test.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ ../../sim6502_test.c ../../sim6502.c

check-simulator: sim6502_test
	./sim6502_test

test: all
	$(MAKE) check-simulator
	./test_mem fixed.bin fixed.data grow.bin grow.data

clean:
	rm -f test_mem sim6502_test fixed.bin grow.bin fixed.data grow.data fixed.o65 grow.o65 libmem-test.inc
