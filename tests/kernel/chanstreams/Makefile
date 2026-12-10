CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test clean
all: test_chanstreams chanstreams.bin noungetc.bin

# 4 channels with 64-byte ring buffers, like the streams suite
chanstreams.o65: fixture.a65 ../../../kernel/channels.a65 ../../../kernel/buffers.a65 ../../../kernel/jmptbl.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGCHAN_NUM=4 -DNGBUF_NUM=4 -DNGBUF_SIZE=64 -o $@ fixture.a65

noungetc.o65: fixture.a65 ../../../kernel/channels.a65 ../../../kernel/buffers.a65 ../../../kernel/jmptbl.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -bb 16384 -DNGCHAN_NUM=4 -DNGBUF_NUM=4 -DNGBUF_SIZE=64 -DDISABLE_UNGETC -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

test_chanstreams: test_chanstreams.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_chanstreams.c ../../sim6502.c

test: all
	./test_chanstreams chanstreams.bin
	./test_chanstreams noungetc.bin noungetc

clean:
	rm -f test_chanstreams chanstreams.bin chanstreams.o65 noungetc.bin noungetc.o65
