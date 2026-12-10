CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test clean
all: test_buffers default.bin small.bin wide.bin single.bin maximum.bin maxsmall.bin maxdefault.bin

default.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -o $@ fixture.a65

small.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=3 -DNGBUF_SIZE=32 -o $@ fixture.a65

wide.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=5 -DNGBUF_SIZE=128 -o $@ fixture.a65

single.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=1 -DNGBUF_SIZE=32 -o $@ fixture.a65

maximum.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=127 -DNGBUF_SIZE=128 -o $@ fixture.a65

maxsmall.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=127 -DNGBUF_SIZE=32 -o $@ fixture.a65

maxdefault.o65: fixture.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGBUF_NUM=127 -DNGBUF_SIZE=64 -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

test_buffers: test_buffers.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_buffers.c ../../sim6502.c

test: all
	./test_buffers default.bin 12 64
	./test_buffers small.bin 3 32
	./test_buffers wide.bin 5 128
	./test_buffers single.bin 1 32
	./test_buffers maximum.bin 127 128
	./test_buffers maxsmall.bin 127 32
	./test_buffers maxdefault.bin 127 64
	@set -e; trap 'rm -f invalid.o65 invalid.log' EXIT; \
		if $(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 \
			-DNGBUF_NUM=128 -DNGBUF_SIZE=32 -o invalid.o65 fixture.a65 >invalid.log 2>&1; then \
			echo "NGBUF_NUM=128 unexpectedly accepted"; exit 1; \
		fi; \
		grep -q 'NGBUF_NUM must be 1..127' invalid.log || { cat invalid.log; exit 1; }; \
		for size in 0 1 31 33 256; do \
			if $(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 \
				-DNGBUF_SIZE=$$size -o invalid.o65 fixture.a65 >invalid.log 2>&1; then \
				echo "NGBUF_SIZE=$$size unexpectedly accepted"; exit 1; \
			fi; \
			grep -q 'NGBUF_SIZE must be 32, 64, or 128' invalid.log || { cat invalid.log; exit 1; }; \
		done

clean:
	rm -f test_buffers default.bin small.bin wide.bin single.bin maximum.bin maxsmall.bin maxdefault.bin \
		default.o65 small.o65 wide.o65 single.o65 maximum.o65 maxsmall.o65 maxdefault.o65
