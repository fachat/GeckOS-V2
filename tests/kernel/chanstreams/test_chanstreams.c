#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The streams test suite, ported to the channel API (4 channels, 64-byte ring buffers). */
enum {
	BASE = 0x2000, BSS = 0x4000, STOP = 0xffef,
	MEMSYS = 0xfff0, MEMTASK = 0xfff1, TESTSTD = 0xfff2, SENDSIG = 0xfff3,
	NOTIMP_ENTRY = 0xfff4,
	INIBUF = BASE, INICHAN = BASE + 3, GETCHAN = BASE + 6,
	FRECHAN = BASE + 9, CPUT = BASE + 12, CGET = BASE + 15,
	CHANCMD = BASE + 18,
	TABLE = BASE + 31, OLD_GETSTR = TABLE + 9, OLD_FRESTR = TABLE + 12,
	OLD_PUTC = TABLE + 15, OLD_GETC = TABLE + 18,
	OLD_UNGETC = TABLE + 21, OLD_STRCMD = TABLE + 24,
	NEW_GETCHAN = TABLE + 0x6f, NEW_FRECHAN = TABLE + 0x72,
	NEW_CPUT = TABLE + 0x75, NEW_CGET = TABLE + 0x78,
	NEW_CHANCMD = TABLE + 0x7b, NEW_CUNGET = TABLE + 0x7e,
	SIG_FGPID = TABLE + 0x81,
	GET = 0, REG_RD, REG_WR, CLR, EOF_CMD, NUL, FRE, STAT, NUMBYTES,
	RWCNT, ESTAT, SSTAT, CSTAT, FGPID, FGSIG, GETFGPID,
	NOTIMP = 255, ILLPAR = 253, NOCHAN = 251, SFULL = 250, SEMPTY = 249,
	END = 246, NOREADER = 245
};

static Sim6502 c;
static unsigned char image[0x4000];
static size_t image_len;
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
			c.a = 0xaa; c.y = 0xbb;
			sim6502_rts(&c); break;
		case NOTIMP_ENTRY:
			c.a = NOTIMP; c.p |= C6502_C;
			sim6502_rts(&c); break;
		case SENDSIG:
			if (!mapped || !(c.p & C6502_I) || !(c.p & C6502_C))
				fault = 1;
			signals++; signal_pid = c.x; signal_mask = c.a;
			c.a = signal_result;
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
	memset(c.mem + BSS, 0xa5, 0x8000);
	mapped = fault = signals = signal_pid = signal_mask = signal_result = 0;
	initial_i = 0;
	return call(INIBUF, 0, 0, 0) && call(INICHAN, 0, 0, 0);
}
static int cmd(int command, int stream, int y)
{
	return call(CHANCMD, command, stream, y);
}
static int result(int value, int carry)
{
	return c.a == value && !!(c.p & C6502_C) == carry;
}
static int allocate(int expected)
{
	return call(GETCHAN, 0x55, 0xa5, 0x37) && result(0, 0) &&
		c.x == expected && c.y == 0x37;
}

static int allocation(void)
{
	int i;
	CHECK(setup());
	for (i = 0; i < 4; i++) CHECK(allocate(i));
	CHECK(call(GETCHAN, 0, 0, 0x37) && result(NOCHAN, 1));
	CHECK(call(FRECHAN, 0, 2, 0x37) && result(0, 0) && c.y == 0x37);
	CHECK(allocate(2));
	CHECK(cmd(RWCNT, 2, 0) && result(1, 0) && c.y == 1);
	CHECK(call(FRECHAN, 0, 4, 0) && result(ILLPAR, 1));
	CHECK(cmd(GET, 99, 0x37) && result(NOCHAN, 1));
	CHECK(cmd(FRE, 1, 0) && result(0, 0));
	CHECK(cmd(GET, 99, 0x37) && result(0, 0) && c.x == 1 && c.y == 0x37);
	CHECK(call(INICHAN, 0, 0, 0));
	CHECK(call(INIBUF, 0, 0, 0));
	CHECK(allocate(0));
	return 1;
}

static int fifo_and_wrap(void)
{
	int i;
	CHECK(setup()); CHECK(allocate(0)); CHECK(allocate(1));
	CHECK(call(CGET, 0, 0, 0x71) && result(SEMPTY, 1) && c.y == 0x71);
	for (i = 0; i < 63; i++)
		CHECK(call(CPUT, i, 0, 0x71) && result(i, 0) && c.y == 0x71);
	CHECK(call(CPUT, 0xee, 0, 0) && result(SFULL, 1));
	CHECK(cmd(STAT, 0, 0) && result(SFULL, 1));
	for (i = 0; i < 40; i++)
		CHECK(call(CGET, 0, 0, 0x71) && result(i, 0) && c.y == 0x71);
	for (i = 0; i < 40; i++)
		CHECK(call(CPUT, 0x80 + i, 0, 0) && result(0x80 + i, 0));
	CHECK(call(CPUT, 0xa5, 1, 0) && result(0xa5, 0));
	for (i = 40; i < 63; i++)
		CHECK(call(CGET, 0, 0, 0) && result(i, 0));
	for (i = 0; i < 40; i++)
		CHECK(call(CGET, 0, 0, 0) && result(0x80 + i, 0));
	CHECK(call(CGET, 0, 1, 0) && result(0xa5, 0));
	CHECK(call(CGET, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int lifecycle(void)
{
	CHECK(setup()); CHECK(allocate(0));
	CHECK(cmd(REG_RD, 0, 0) && result(0, 0));
	CHECK(cmd(REG_WR, 0, 0) && result(0, 0));
	CHECK(cmd(RWCNT, 0, 0) && result(2, 0) && c.y == 2);
	CHECK(cmd(EOF_CMD, 0, 0) && result(0, 0));
	CHECK(cmd(RWCNT, 0, 0) && result(1, 0) && c.y == 2);
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(call(CPUT, 0x42, 0, 0) && result(0x42, 0));
	CHECK(cmd(EOF_CMD, 0, 0) && result(0, 0));
	CHECK(cmd(EOF_CMD, 0, 0) && result(NOTIMP, 1));
	CHECK(call(CGET, 0, 0, 0) && result(0x42, 0));
	CHECK(call(CGET, 0, 0, 0) && result(END, 1));
	CHECK(cmd(STAT, 0, 0) && result(END, 1));
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(cmd(NUL, 0, 0) && result(ILLPAR, 1)); /* channel is released now */
	CHECK(call(CPUT, 1, 0, 0) && result(NOCHAN, 1));
	CHECK(allocate(0));
	CHECK(cmd(NUL, 0, 0) && result(0, 0));
	CHECK(call(CPUT, 1, 0, 0) && result(NOREADER, 1));
	CHECK(cmd(STAT, 0, 0) && result(NOREADER, 1));
	CHECK(cmd(FRE, 0, 0) && result(NOTIMP, 1));
	CHECK(allocate(0));
	CHECK(cmd(RWCNT, 0, 0) && result(1, 0) && c.y == 1);
	CHECK(cmd(SSTAT, 0, 0xff) && result(0, 0));
	CHECK(cmd(FGPID, 0, 7) && result(0, 0));
	CHECK(call(CPUT, 0x55, 0, 0) && result(0x55, 0));
	CHECK(call(FRECHAN, 0, 0, 0) && result(0, 0));
	CHECK(allocate(0));
	CHECK(cmd(ESTAT, 0, 0) && result(SEMPTY, 1) && c.y == 0);
	CHECK(cmd(GETFGPID, 0, 0) && result(0, 0) && c.y == 255);
	CHECK(call(CGET, 0, 0, 0) && result(SEMPTY, 1));
	return 1;
}

static int commands(void)
{
	int i;
	CHECK(setup()); CHECK(allocate(0)); CHECK(allocate(1));
	CHECK(cmd(STAT, 0, 0) && result(SEMPTY, 1));
	CHECK(cmd(NUMBYTES, 0, 0) && result(0, 0) && c.y == 0);
	for (i = 0; i < 63; i++) {
		CHECK(call(CPUT, i, 0, 0) && result(i, 0));
		CHECK(cmd(NUMBYTES, 0, 0) && result(i + 1, 0) && c.y == 0);
		if (i < 62) CHECK(cmd(STAT, 0, 0) && result(0, 0));
	}
	CHECK(cmd(STAT, 0, 0) && result(SFULL, 1));
	CHECK(cmd(SSTAT, 0, 0xa5) && result(0, 0));
	CHECK(cmd(CSTAT, 0, 0x21) && result(0, 0));
	CHECK(cmd(ESTAT, 0, 0) && result(SFULL, 1) && c.y == 0x84);
	CHECK(cmd(CLR, 0, 0x55) && result(0, 0) && c.y == 0x55);
	CHECK(cmd(NUMBYTES, 0, 0) && result(0, 0));
	CHECK(cmd(ESTAT, 0, 0) && result(SEMPTY, 1) && c.y == 0);
	CHECK(cmd(0x80, 0, 0) && result(NOTIMP, 1));
	CHECK(cmd(STAT, 4, 0) && result(ILLPAR, 1));
	CHECK(call(CGET, 0, 4, 0x77) && result(NOCHAN, 1) && c.y == 0x77);
	CHECK(call(CPUT, 1, 4, 0x77) && result(NOCHAN, 1) && c.y == 0x77);
	CHECK(call(CPUT, 1, 1, 0x77) && result(1, 0) && c.x == 1 && c.y == 0x77);
	CHECK(call(CGET, 0, 1, 0) && result(1, 0));
	initial_i = C6502_I;
	CHECK(call(CGET, 0, 0, 0) && result(SEMPTY, 1));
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
			CHECK(call(CPUT, value, 0, 0));
			if (count == 63) CHECK(result(SFULL, 1));
			else {
				CHECK(result(value, 0));
				queue[(head + count++) % 63] = value;
			}
			break;
		case 2:
			CHECK(call(CGET, 0, 0, 0));
			if (!count) CHECK(result(SEMPTY, 1));
			else {
				CHECK(result(queue[head], 0));
				head = (head + 1) % 63; count--;
			}
			break;
		default:
			CHECK(cmd(NUMBYTES, 0, 0));
			CHECK(result(count, 0) && c.y == 0);
			break;
		}
	}
	while (count) {
		CHECK(call(CGET, 0, 0, 0) && result(queue[head], 0));
		head = (head + 1) % 63; count--;
	}
	CHECK(call(CGET, 0, 0, 0) && result(SEMPTY, 1));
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
	return 1;
}

static int jump_table(void)
{
	int i, recv;
	CHECK(setup());
	CHECK(call(OLD_GETSTR, 0, 0xfd, 0x33) && result(0, 0) && c.x == 0);
	CHECK(call(NEW_GETCHAN, 0, 0, 0x33) && result(0, 0) && c.x == 1);
	CHECK(call(NEW_CPUT, 0x31, 0xfd, 0x33) && result(0x31, 0) &&
		c.x == 1 && c.y == 0x33);
	CHECK(call(OLD_GETC, 0, 0xfd, 0x33) && result(0x31, 0) && c.x == 1);
	CHECK(call(OLD_PUTC, 0x42, 0xfd, 0x33) && result(0x42, 0) &&
		c.x == 1 && c.y == 0x33);
	CHECK(call(NEW_CGET, 0, 0xfd, 0x33) && result(0x42, 0) &&
		c.x == 1 && c.y == 0x33);
	CHECK(call(NEW_CPUT, 0x55, 1, 0) && result(0x55, 0));
	CHECK(call(OLD_GETC, 0, 0xfd, 0x33) && result(0x55, 0) &&
		c.x == 1 && c.y == 0x33);
	CHECK(call(OLD_STRCMD, SSTAT, 0xfd, 0x23) && result(0, 0) && c.y == 0x23);
	CHECK(call(NEW_CHANCMD, ESTAT, 0xfd, 0) && result(SEMPTY, 1) &&
		c.x == 1 && c.y == 0x23);
	CHECK(call(NEW_CHANCMD, GET, 0xfd, 0x33) && result(0, 0) && c.x == 2 &&
		c.y == 0x33);
	CHECK(call(SIG_FGPID, 8, 1, 0x55) && c.a == 8 && c.x == 1 && c.y == 0x55);
	CHECK(call(OLD_STRCMD, GETFGPID, 0xfd, 0) && result(0, 0) && c.y == 8);
	CHECK(call(SIG_FGPID, 9, 0xff, 0x55) && c.a == 9 && c.x == 0xff && c.y == 0x55);
	CHECK(call(NEW_CHANCMD, GETFGPID, 1, 0) && result(0, 0) && c.y == 8);

	CHECK(call(NEW_CUNGET, 0x5a, 0xfd, 0x33) && result(0x5a, 0) &&
		c.x == 1 && c.y == 0x33);
	CHECK(call(OLD_GETC, 0, 1, 0) && result(0x5a, 0));
	CHECK(call(NEW_CUNGET, 0x5a, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	CHECK(call(OLD_UNGETC, 0x5a, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	CHECK(call(NEW_CPUT, 0x5a, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	CHECK(call(OLD_PUTC, 0x5a, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	CHECK(call(NEW_CGET, 0, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	CHECK(call(OLD_GETC, 0, 4, 0x33) && result(NOCHAN, 1) && c.y == 0x33);
	for (i = 0; i < 63; i++)
		CHECK(call(i & 1 ? OLD_UNGETC : NEW_CUNGET, i, 0xfd, 0x33) &&
			result(i, 0) && c.x == 1 && c.y == 0x33);
	CHECK(call(NEW_CUNGET, 0xff, 0xfd, 0) && result(SFULL, 1));
	for (i = 62; i >= 0; i--)
		CHECK(call(OLD_GETC, 0, 0xfd, 0) && result(i, 0));
	CHECK(call(OLD_GETC, 0, 0xfd, 0) && result(SEMPTY, 1));
	CHECK(call(OLD_STRCMD, NUL, 0xfd, 0) && result(0, 0));
	CHECK(call(OLD_UNGETC, 1, 0xfd, 0) && result(NOREADER, 1));
	CHECK(call(NEW_CUNGET, 1, 0xfd, 0) && result(NOREADER, 1));
	CHECK(call(OLD_STRCMD, REG_RD, 0xfd, 0) && result(0, 0));
	CHECK(call(NEW_FRECHAN, 0, 0xfd, 0x33) && result(0, 0) && c.y == 0x33);
	CHECK(call(NEW_CGET, 0, 1, 0) && result(NOCHAN, 1));
	CHECK(call(OLD_FRESTR, 0, 0, 0) && result(0, 0));
	initial_i = C6502_I;
	CHECK(call(OLD_UNGETC, 0x77, 2, 0) && result(0x77, 0));
	CHECK(call(OLD_GETC, 0, 2, 0) && result(0x77, 0));
	/* A 256-byte ring: push backwards across offset zero and a page. */
	recv = (c.mem[BASE + 23] | (c.mem[BASE + 24] << 8)) + 2 * 24 + 10;
	c.mem[recv] = 3; c.mem[recv + 1] = 0x35; c.mem[recv + 2] = 0;
	c.mem[recv + 7] = 0; c.mem[recv + 8] = 0;
	for (i = 0; i < 255; i++)
		CHECK(call(NEW_CUNGET, i, 2, 0) && result(i, 0));
	CHECK(call(OLD_UNGETC, 0, 2, 0) && result(SFULL, 1));
	CHECK(call(NEW_CHANCMD, NUMBYTES, 2, 0) && result(255, 0) && c.y == 0);
	for (i = 254; i >= 0; i--)
		CHECK(call(OLD_GETC, 0, 2, 0) && result(i, 0));
	CHECK(call(OLD_GETC, 0, 2, 0) && result(SEMPTY, 1));
	return 1;
}

int main(int argc, char **argv)
{
	static const struct { const char *name; int (*run)(void); } tests[] = {
		{"allocation and reuse", allocation}, {"FIFO and wraparound", fifo_and_wrap},
		{"reader/writer lifecycle", lifecycle},
		{"commands and status", commands}, {"foreground and signals", foreground},
		{"mixed operations", sequence}, {"jump table routing", jump_table}
	};
	unsigned i;
	int failures = 0;
	FILE *f;
	if ((argc != 2 && argc != 3) || !(f = fopen(argv[1], "rb"))) return 2;
	image_len = fread(image, 1, sizeof image, f);
	fclose(f);
	if (argc == 3) {
		if (strcmp(argv[2], "noungetc")) return 2;
		return !(setup() && allocate(0) &&
			call(NEW_CUNGET, 1, 0, 0) && result(1, 0) &&
			call(OLD_UNGETC, 2, 0, 0) && result(2, 0) &&
			call(NEW_CGET, 0, 0, 0) && result(2, 0) &&
			call(OLD_GETC, 0, 0, 0) && result(1, 0));
	}
	for (i = 0; i < sizeof tests / sizeof tests[0]; i++) {
		int ok = tests[i].run();
		printf("%s %s\n", ok ? "PASS" : "FAIL", tests[i].name);
		failures += !ok;
	}
	printf("%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
