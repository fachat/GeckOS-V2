CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror
XAFLAGS = -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384
DEPS = fixture.a65 ../../../kernel/channels.a65 ../../../kernel/buffers.a65 ../../../include/kdefs.i65

.PHONY: all test clean
all: test_channels default.bin small.bin wide.bin

default.o65: $(DEPS)
	$(XA) $(XAFLAGS) -o $@ fixture.a65

small.o65: $(DEPS)
	$(XA) $(XAFLAGS) -DNGCHAN_NUM=3 -DNGBUF_NUM=2 -DNGBUF_SIZE=32 -o $@ fixture.a65

wide.o65: $(DEPS)
	$(XA) $(XAFLAGS) -DNGCHAN_NUM=127 -DNGBUF_NUM=127 -DNGBUF_SIZE=128 -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

test_channels: test_channels.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_channels.c ../../sim6502.c

test: all
	./test_channels default.bin 8 12 64
	./test_channels small.bin 3 2 32
	./test_channels wide.bin 127 127 128
	@set -e; trap 'rm -f invalid.o65 invalid.log' EXIT; \
		for n in 0 128; do \
			if $(XA) $(XAFLAGS) -DNGCHAN_NUM=$$n -o invalid.o65 fixture.a65 >invalid.log 2>&1; then \
				echo "NGCHAN_NUM=$$n unexpectedly accepted"; exit 1; \
			fi; \
			grep -q 'NGCHAN_NUM must be 1..127' invalid.log || { cat invalid.log; exit 1; }; \
		done

clean:
	rm -f test_channels default.bin small.bin wide.bin default.o65 small.o65 wide.o65
