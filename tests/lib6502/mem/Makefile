CC ?= cc
XA ?= xa
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test check-simulator clean
all: test_mem fixed.bin grow.bin

libmem-test.inc: ../../../lib6502/libmem.a65 prepare.py
	python3 prepare.py $< $@

fixed.bin: fixture.a65 libmem-test.inc
	$(XA) -o $@ fixture.a65

grow.bin: fixture.a65 libmem-test.inc
	$(XA) -DLIBMEM_ALLOC_SBRK -o $@ fixture.a65

test_mem: test_mem.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_mem.c ../../sim6502.c

sim6502_test: ../../sim6502_test.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ ../../sim6502_test.c ../../sim6502.c

check-simulator: sim6502_test
	./sim6502_test

test: all
	$(MAKE) check-simulator
	./test_mem fixed.bin grow.bin

clean:
	rm -f test_mem sim6502_test fixed.bin grow.bin libmem-test.inc
