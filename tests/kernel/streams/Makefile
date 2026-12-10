CC ?= cc
XA ?= xa
RELOC65 ?= reloc65
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror

.PHONY: all test check-simulator clean
all: test_streams streams.bin streams.data noungetc.bin noungetc.data \
	nostreams.bin nostreams.data mapzero.bin mapzero.data

streams.o65: fixture.a65 ../../../kernel/streams.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -o $@ fixture.a65

noungetc.o65: fixture.a65 ../../../kernel/streams.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -DDISABLE_UNGETC -o $@ fixture.a65

nostreams.o65: fixture.a65 ../../../kernel/streams.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -DNO_STREAMS -o $@ fixture.a65

mapzero.o65: fixture.a65 ../../../kernel/streams.a65 ../../../include/kdefs.i65
	$(XA) -I../../.. -R -bt 8192 -bz 128 -bd 768 -DMAP_ZERO -o $@ fixture.a65

%.bin: %.o65
	$(RELOC65) -xt -o $@ $<

%.data: %.o65
	$(RELOC65) -xd -o $@ $<

test_streams: test_streams.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ test_streams.c ../../sim6502.c

sim6502_test: ../../sim6502_test.c ../../sim6502.c ../../sim6502.h
	$(CC) $(CFLAGS) -o $@ ../../sim6502_test.c ../../sim6502.c

check-simulator: sim6502_test
	./sim6502_test

test: all check-simulator
	./test_streams streams.bin streams.data normal
	./test_streams mapzero.bin mapzero.data normal
	./test_streams noungetc.bin noungetc.data noungetc
	./test_streams nostreams.bin nostreams.data nostreams

clean:
	rm -f test_streams sim6502_test streams.bin streams.data streams.o65 \
		noungetc.bin noungetc.data noungetc.o65 nostreams.bin nostreams.data \
		nostreams.o65 mapzero.bin mapzero.data mapzero.o65
