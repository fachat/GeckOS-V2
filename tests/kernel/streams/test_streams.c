#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	DATA = 0x300, BASE = 0x2000, STOP = 0xffef,
	MEMSYS = 0xfff0, MEMTASK = 0xfff1, TESTSTD = 0xfff2, SENDSIG = 0xfff3,
	NOTIMP_ENTRY = 0xfff4,
	INIT = BASE, GETSTR = BASE + 3, FRESTR = BASE + 6,
	GETC = BASE + 9, PUTC = BASE + 12, UNGETC = BASE + 15,
	STRCMD = BASE + 18, SIG_FGPID = BASE + 21,
	RWCNT_ENTRY = BASE + 24, RWANZ_ENTRY = BASE + 27,
	GET = 0, REG_RD, REG_WR, CLR, EOF_CMD, NUL, FRE, STAT, NUMBYTES,
	RWCNT, ESTAT, SSTAT, CSTAT, FGPID, FGSIG, GETFGPID,
	NOTIMP = 255, NOSTR = 251, SFULL = 250, SEMPTY = 249,
	SHWM = 247, END = 246, NOREADER = 245
};

static Sim6502 c;
static unsigned char image[0x4000], data[0x1d00];
static size_t image_len, data_len;
static int mapped, fault, signals, signal_pid, signal_mask, signal_result;
static int initial_i;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "  %s:%d: %s (A=%02x X=%02x Y=%02x P=%02x)\n", \
		__func__, __LINE__, #expr, c.a, c.x, c.y, c.p); return 0; \
} } while (0)

static int call(int entry, int a, int x, int y)
{
	unsigned long start = c.steps;
	c.a = a; c.x = x; c.y = y; c.p = C6502_U | initial_i;
	c.sp = 0xfd;
	c.mem[0x1ff] = (STOP - 1) >> 8;
	c.mem[0x1fe] = (STOP - 1) & 255;
	c.pc = entry;
	while (c.pc != STOP && c.steps - start < 100000 && !fault) {
		switch (c.pc) {
		case MEMSYS:
			if (mapped++) fault = 1;
			sim6502_rts(&c); break;
		case MEMTASK:
			if (mapped != 1) fault = 1;
			mapped--;
			sim6502_rts(&c); break;
		case TESTSTD:
			if (!mapped || !(c.p & C6502_I)) fault = 1;
			if (c.x == 0xfd) c.x = 1;
			sim6502_rts(&c); break;
		case SENDSIG:
			if (!mapped || !(c.p & C6502_I) || !(c.p & C6502_C))
				fault = 1;
			signals++; signal_pid = c.x; signal_mask = c.a;
			c.a = signal_result;
			sim6502_rts(&c); break;
		case NOTIMP_ENTRY:
			c.a = NOTIMP; c.p |= C6502_C;
			sim6502_rts(&c); break;
		default: {
			unsigned pc = c.pc;
			int error = sim6502_step(&c);
			if (error) {
				fprintf(stderr, "  unsupported opcode $%02x at $%04x\n",
					error - 1, pc);
				fault = 1;
			}
		}
		}
	}
	if (c.pc != STOP || c.sp != 0xff || mapped || fault ||
	    (c.p & C6502_I) != initial_i) {
		fprintf(stderr, "  call $%04x pc=$%04x sp=$%02x map=%d fault=%d steps=%lu\n",
			entry, c.pc, c.sp, mapped, fault, c.steps - start);
		fault = 1;
		return 0;
	}
	return 1;
}

static int setup(void)
{
	memset(&c, 0, sizeof c);
	memcpy(c.mem + BASE, image, image_len);
	memcpy(c.mem + DATA, data, data_len);
	mapped = fault = signals = signal_pid = signal_mask = signal_result = 0;
	initial_i = 0;
	return call(INIT, 0, 0, 0);
}
static int cmd(int command, int stream, int y)
{
	return call(STRCMD, command, stream, y);
}
static int result(int value, int carry)
{
	return c.a == value && !!(c.p & C6502_C) == carry;
}
static int allocate(int expected)
{
	return call(GETSTR, 0x55, 0xa5, 0x37) && result(0, 0) &&
		c.x == expected && c.y == 0x37;
}

static int allocation(void)
{
	int i;
	CHECK(setup());
	for (i = 0; i < 4; i++) CHECK(allocate(i));
	CHECK(call(GETSTR, 0, 0, 0x37) && result(NOSTR, 1));
	CHECK(call(FRESTR, 0, 2, 0x37) && result(0, 0) && c.y == 0x37);
	CHECK(allocate(2));
	CHECK(cmd(RWCNT, 2, 0) && result(1, 1) && c.y == 1);
	CHECK(call(FRESTR, 0, 4, 0) && result(NOSTR, 1));
	CHECK(cmd(GET, 99, 0x37) && result(NOSTR, 1));
	CHECK(cmd(FRE, 1, 0) && result(0, 0));
	CHECK(cmd(GET, 99, 0x37) && result(0, 0) && c.x == 1 && c.y == 0x37);
	CHECK(call(INIT, 0, 0, 0));
	CHECK(allocate(0));
	return 1;
}

static int fifo_and_wrap(void)
{
	int i;
	CHECK(setup()); CHECK(allocate(0)); CHECK(allocate(1));
	CHECK(call(GETC, 0, 0, 0x71) && result(SEMPTY, 1) && c.y == 0x71);
	for (i = 0; i < 63; i++)
		CHECK(call(PUTC, i, 0, 0x71) && result(i, 0) && c.y == 0x71);
	CHECK(call(PUTC, 0xee, 0, 0) && result(SFULL, 1));
	CHECK(cmd(STAT, 0, 0) && result(SFULL, 1));
	for (i = 0; i < 40; i++)
		CHECK(call(GETC, 0, 0, 0x71) && result(i, 0) && c.y == 0x71);
	for (i = 0; i < 40; i++)
		CHECK(call(PUTC, 0x80 + i, 0, 0) && result(0x80 + i, 0));
	CHECK(call(PUTC, 0xa5, 1, 0) && result(0xa5, 0));
	for (i = 40; i < 63; i++)
		CHECK(call(GETC, 0, 0, 0) && result(i, 0));
	for (i = 0; i < 40; i++)
		CHECK(call(GETC, 0, 0, 0) && result(0x80 + i, 0));
	CHECK(call(GETC, 0, 1, 0) && result(0xa5, 0));
	CHECK(call(GETC, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int pushback(void)
{
	int i;
	CHECK(setup()); CHECK(allocate(0));
	CHECK(call(UNGETC, 0x11, 0, 0x55) && result(0x11, 0) && c.y == 0x55);
	CHECK(call(UNGETC, 0x22, 0, 0) && result(0x22, 0));
	CHECK(call(GETC, 0, 0, 0) && result(0x22, 0));
	CHECK(call(GETC, 0, 0, 0) && result(0x11, 0));
	for (i = 0; i < 63; i++) CHECK(call(UNGETC, i, 0, 0) && result(i, 0));
	CHECK(call(UNGETC, 0xee, 0, 0) && result(SFULL, 1));
	for (i = 62; i >= 0; i--) CHECK(call(GETC, 0, 0, 0) && result(i, 0));
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(call(UNGETC, 1, 0, 0) && result(NOREADER, 1));
	return 1;
}

static int lifecycle(void)
{
	CHECK(setup()); CHECK(allocate(0));
	CHECK(cmd(REG_RD, 0, 0) && result(0, 0));
	CHECK(cmd(REG_WR, 0, 0) && result(0, 0));
	CHECK(cmd(RWCNT, 0, 0) && result(2, 1) && c.y == 2);
	CHECK(call(RWCNT_ENTRY, 0, 0, 0) && result(2, 1) && c.y == 2);
	CHECK(call(RWANZ_ENTRY, 0, 0, 0) && result(2, 1) && c.y == 2);
	CHECK(cmd(EOF_CMD, 0, 0) && result(0, 0));
	CHECK(call(RWCNT_ENTRY, 0, 0, 0) && result(1, 1) && c.y == 2);
	CHECK(call(RWANZ_ENTRY, 0, 0, 0) && result(1, 1) && c.y == 2);
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(call(PUTC, 0x42, 0, 0) && result(0x42, 0));
	CHECK(cmd(EOF_CMD, 0, 0) && result(0, 0));
	CHECK(cmd(EOF_CMD, 0, 0) && result(NOTIMP, 1));
	CHECK(call(GETC, 0, 0, 0) && result(0x42, 0));
	CHECK(call(GETC, 0, 0, 0) && result(END, 1));
	CHECK(cmd(STAT, 0, 0) && result(END, 1));
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(cmd(NUL, 0, 0) && result(NOTIMP, 1));
	CHECK(call(PUTC, 1, 0, 0) && result(NOREADER, 1));
	CHECK(cmd(STAT, 0, 0) && result(NOREADER, 1));
	CHECK(allocate(0));
	CHECK(cmd(RWCNT, 0, 0) && result(1, 1) && c.y == 1);
	CHECK(cmd(SSTAT, 0, 0xff) && result(0xff, 1));
	CHECK(cmd(FGPID, 0, 7) && result(0, 0));
	CHECK(call(PUTC, 0x55, 0, 0) && result(0x55, 0));
	CHECK(call(FRESTR, 0, 0, 0) && result(0, 0));
	CHECK(allocate(0));
	CHECK(cmd(ESTAT, 0, 0) && result(SEMPTY, 1) && c.y == 0);
	CHECK(cmd(GETFGPID, 0, 0) && result(0, 0) && c.y == 255);
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(cmd(FRE, 0, 0) && result(NOTIMP, 1));
	CHECK(allocate(0));
	return 1;
}

static int commands(void)
{
	int i;
	CHECK(setup()); CHECK(allocate(0)); CHECK(allocate(1));
	CHECK(cmd(STAT, 0, 0) && result(SEMPTY, 1));
	CHECK(cmd(NUMBYTES, 0, 0) && result(63, 1));
	for (i = 0; i < 63; i++) {
		CHECK(call(PUTC, i, 0, 0) && result(i, 0));
		if (i == 0 || i == 30) CHECK(cmd(STAT, 0, 0) && result(0, 0));
		if (i == 31 || i == 61) CHECK(cmd(STAT, 0, 0) && result(SHWM, 1));
	}
	CHECK(cmd(NUMBYTES, 0, 0) && result(0, 0));
	CHECK(cmd(SSTAT, 0, 0xa5) && result(0xa5, 1));
	CHECK(cmd(CSTAT, 0, 0x21) && result(0x84, 1));
	CHECK(cmd(ESTAT, 0, 0) && result(SFULL, 1) && c.y == 0x84);
	CHECK(cmd(CLR, 0, 0x55) && result(0, 0) && c.y == 0x55);
	CHECK(cmd(ESTAT, 0, 0) && result(SEMPTY, 1) && c.y == 0);
	CHECK(cmd(0x80, 0, 0) && result(NOTIMP, 1));
	CHECK(cmd(STAT, 4, 0) && result(NOSTR, 1));
	CHECK(call(GETC, 0, 4, 0x77) && result(NOSTR, 1) && c.y == 0x77);
	CHECK(call(PUTC, 1, 4, 0x77) && result(NOSTR, 1) && c.y == 0x77);
	CHECK(call(UNGETC, 1, 4, 0x77) && result(NOSTR, 1) && c.y == 0x77);
	CHECK(call(PUTC, 1, 0xfd, 0x77) && result(1, 0) && c.x == 1 && c.y == 0x77);
	CHECK(call(GETC, 0, 1, 0) && result(1, 0));
	initial_i = C6502_I;
	CHECK(call(GETC, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int sequence(void)
{
	unsigned char queue[63];
	unsigned state = 0x1234, i, count = 0, head = 0;
	CHECK(setup()); CHECK(allocate(0));
	for (i = 0; i < 4000; i++) {
		unsigned value;
		state = state * 1664525u + 1013904223u;
		value = (state >> 16) & 255;
		switch ((state >> 8) % 4) {
		case 0:
		case 1:
			CHECK(call(PUTC, value, 0, 0));
			if (count == 63) CHECK(result(SFULL, 1));
			else {
				CHECK(result(value, 0));
				queue[(head + count++) % 63] = value;
			}
			break;
		case 2:
			CHECK(call(GETC, 0, 0, 0));
			if (!count) CHECK(result(SEMPTY, 1));
			else {
				CHECK(result(queue[head], 0));
				head = (head + 1) % 63; count--;
			}
			break;
		default:
			CHECK(cmd(NUMBYTES, 0, 0));
			CHECK(result(63 - count, count != 63));
			break;
		}
	}
	while (count) {
		CHECK(call(GETC, 0, 0, 0) && result(queue[head], 0));
		head = (head + 1) % 63; count--;
	}
	CHECK(call(GETC, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int disabled(void)
{
	static const int entries[] = { GETSTR, FRESTR, GETC, PUTC, UNGETC, STRCMD };
	unsigned i;
	CHECK(setup());
	for (i = 0; i < sizeof entries / sizeof entries[0]; i++)
		CHECK(call(entries[i], 0, 0, 0) && result(NOTIMP, 1));
	return 1;
}

static int ungetc_disabled(void)
{
	CHECK(setup()); CHECK(allocate(0));
	CHECK(call(UNGETC, 1, 0, 0) && result(NOTIMP, 1));
	CHECK(call(GETC, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int foreground(void)
{
	CHECK(setup()); CHECK(allocate(0));
	CHECK(cmd(GETFGPID, 0, 0) && result(0, 0) && c.y == 255);
	CHECK(cmd(FGSIG, 0, 0x20) && result(0, 0) && !signals);
	c.mem[0x40] = 7;
	CHECK(cmd(FGPID, 0, 7) && result(0, 0));
	CHECK(cmd(FGPID, 0, 8) && result(0, 0));
	CHECK(cmd(GETFGPID, 0, 0) && result(0, 0) && c.y == 8);
	CHECK(cmd(FGPID, 0, 9) && result(0, 0));
	CHECK(cmd(GETFGPID, 0, 0) && c.y == 8);
	CHECK(cmd(FGSIG, 0, 0x20) && result(0, 0));
	CHECK(signals == 1 && signal_pid == 8 && signal_mask == 0x20);
	signal_result = 0xf0;
	CHECK(cmd(FGSIG, 0, 0x40) && result(0xf0, 1));
	CHECK(call(SIG_FGPID, 11, 0, 0));
	CHECK(cmd(GETFGPID, 0, 0) && c.y == 11);
	return 1;
}

static int load(const char *path, unsigned char *buf, size_t cap, size_t *len, int empty)
{
	FILE *f = fopen(path, "rb");
	int trailing;
	if (!f) { perror(path); return 0; }
	*len = fread(buf, 1, cap, f);
	trailing = fgetc(f);
	if (ferror(f) || (!empty && !*len) || trailing != EOF) {
		fprintf(stderr, "%s: invalid or oversized image\n", path);
		fclose(f); return 0;
	}
	fclose(f); return 1;
}

int main(int argc, char **argv)
{
	static const struct { const char *name; int (*run)(void); } tests[] = {
		{"allocation and reuse", allocation}, {"FIFO and wraparound", fifo_and_wrap},
		{"pushback", pushback}, {"reader/writer lifecycle", lifecycle},
		{"commands and status", commands}, {"foreground and signals", foreground},
		{"mixed operations", sequence}
	};
	unsigned i;
	int failures = 0;
	if (argc != 4 || !load(argv[1], image, sizeof image, &image_len, 0) ||
	    !load(argv[2], data, sizeof data, &data_len, 1)) {
		fprintf(stderr, "usage: %s streams.bin streams.data normal|noungetc|nostreams\n", argv[0]);
		return 2;
	}
	if (!strcmp(argv[3], "nostreams")) {
		int ok = disabled();
		printf("%s streams disabled\n", ok ? "PASS" : "FAIL");
		return ok ? 0 : 1;
	}
	if (!strcmp(argv[3], "noungetc")) {
		int ok = ungetc_disabled();
		printf("%s UNGETC disabled\n", ok ? "PASS" : "FAIL");
		return ok ? 0 : 1;
	}
	if (strcmp(argv[3], "normal")) return 2;
	for (i = 0; i < sizeof tests / sizeof tests[0]; i++) {
		int ok = tests[i].run();
		printf("%s %s\n", ok ? "PASS" : "FAIL", tests[i].name);
		failures += !ok;
	}
	printf("%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
