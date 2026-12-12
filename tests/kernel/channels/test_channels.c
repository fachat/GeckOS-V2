#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	BASE = 0x2000, BSS = 0x4000, STOP = 0xffef,
	MEMSYS = 0xfff0, MEMTASK = 0xfff1, TESTSTD = 0xfff2, SENDSIG = 0xfff3, ACTTASK = 0x40,
	INIBUF = BASE, INICHAN = BASE + 3, GETCHAN = BASE + 6,
	FRECHAN = BASE + 9, CPUT = BASE + 12, CGET = BASE + 15,
	CHANCMD = BASE + 18,
	SC_GET = 0, SC_REG_RD, SC_REG_WR, SC_CLR, SC_EOF, SC_NUL, SC_FRE,
	SC_STAT, SC_NUMBYTES, SC_RWCNT, SC_ESTAT, SC_SSTAT, SC_CSTAT,
	SC_FGPID, SC_FGSIG, SC_GETFGPID,
	NOTIMP = 255, ILLPAR = 253, NOMEM = 252, NOSTR = 251, SFULL = 250,
	SEMPTY = 249, EOF_ERR = 246, NUL = 245,
	CB_ADDR = 0, CB_SIZE = 2, CB_TYPE = 3, CB_TASK = 6, CB_RD = 7,
	CB_WR = 8, CB_ID = 9, CH_RECV = 10, CH_CNTW = 20, CH_CNTR = 21,
	CH_ESTAT = 22, CH_FGPID = 23, CH_LEN = 24, BT_RING = 2, LARGE = 0x3500
};

static Sim6502 cpu;
static int initial_i, mapped, fault, signals, signal_pid, signal_mask;
static int pool, chans, nchan, nbuf, size;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "%s:%d: %s (A=%02x X=%02x Y=%02x P=%02x)\n", \
		__func__, __LINE__, #expr, cpu.a, cpu.x, cpu.y, cpu.p); \
	return 0; \
} } while (0)
#define OK() (!(cpu.p & C6502_C))
#define ERR(e) ((cpu.p & C6502_C) && cpu.a == (e))

static int word(unsigned addr)
{
	return cpu.mem[addr] | (cpu.mem[addr + 1] << 8);
}

static void setword(unsigned addr, int v)
{
	cpu.mem[addr] = v & 255;
	cpu.mem[addr + 1] = v >> 8;
}

static int call(int entry, int a, int x, int y)
{
	unsigned long start = cpu.steps;
	cpu.a = a; cpu.x = x; cpu.y = y;
	cpu.p = C6502_U | initial_i;
	cpu.sp = 0xfd;
	cpu.mem[0x1ff] = (STOP - 1) >> 8;
	cpu.mem[0x1fe] = (STOP - 1) & 255;
	cpu.pc = entry;
	while (cpu.pc != STOP && cpu.steps - start < 100000 && !fault) {
		unsigned pc = cpu.pc;
		int err;
		if (pc == MEMSYS) {
			if (mapped++) fault = 1;
			sim6502_rts(&cpu);
		} else if (pc == MEMTASK) {
			if (mapped != 1) fault = 1;
			mapped--;
			sim6502_rts(&cpu);
		} else if (pc == TESTSTD) {
			if (!mapped || !(cpu.p & C6502_I)) fault = 1;
			sim6502_rts(&cpu);
		} else if (pc == SENDSIG) {
			if (!mapped || !(cpu.p & C6502_I) || !(cpu.p & C6502_C))
				fault = 1;
			signals++; signal_pid = cpu.x; signal_mask = cpu.a;
			cpu.a = 0;
			sim6502_rts(&cpu);
		} else if ((err = sim6502_step(&cpu))) {
			fprintf(stderr, "unsupported opcode $%02x at $%04x\n",
				err - 1, pc);
			fault = 1;
		}
	}
	if (cpu.pc != STOP || cpu.sp != 0xff || mapped || fault ||
	    (cpu.p & C6502_I) != initial_i) {
		fprintf(stderr, "call $%04x failed: pc=$%04x map=%d fault=%d\n",
			entry, cpu.pc, mapped, fault);
		fault = 1;
		return 0;
	}
	return 1;
}

static int ch(int n) { return chans + n * CH_LEN; }

static int fresh(void)
{
	memset(cpu.mem + BSS, 0xa5, 0x8000);
	CHECK(call(INIBUF, 0, 0, 0) && OK());
	CHECK(call(INICHAN, 0, 0, 0) && OK());
	return 1;
}

static int check_new(int n, int id)
{
	int base = ch(n), addr = pool + id * size, b;
	for (b = 0; b < 2; b++) {
		int buf = base + b * CH_RECV;
		CHECK(word(buf + CB_ADDR) == addr);
		CHECK(cpu.mem[buf + CB_SIZE] == size);
		CHECK(cpu.mem[buf + CB_TYPE] == BT_RING);
		CHECK(cpu.mem[buf + CB_TASK] == 0xff);
		CHECK(cpu.mem[buf + CB_RD] == 0 && cpu.mem[buf + CB_WR] == 0);
		CHECK(cpu.mem[buf + CB_ID] == id);
	}
	CHECK(cpu.mem[base + CH_CNTW] == 1 && cpu.mem[base + CH_CNTR] == 1);
	return 1;
}

static int test_alloc(void)
{
	int i, limit = nchan < nbuf ? nchan : nbuf;
	CHECK(fresh());
	for (i = 0; i < limit; i++) {
		CHECK(call(GETCHAN, 0, 0, 0x77) && OK());
		CHECK(cpu.x == i && cpu.y == 0x77);
		CHECK(check_new(i, nbuf - 1 - i));
	}
	CHECK(call(GETCHAN, 0, 0, 0) && ERR(nchan <= nbuf ? NOSTR : NOMEM));
	CHECK(call(FRECHAN, 0, limit - 1, 0) && OK());
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == limit - 1);
	CHECK(call(CHANCMD, SC_GET, 0, 0) && ERR(nchan <= nbuf ? NOSTR : NOMEM));
	/* free everything; all buffers must return to the pool */
	for (i = 0; i < limit; i++)
		CHECK(call(FRECHAN, 0, i, 0) && OK());
	for (i = 0; i < limit; i++)
		CHECK(call(CHANCMD, SC_GET, 0, 0) && OK() && cpu.x == i);
	CHECK(call(CPUT, 1, nchan, 0) && ERR(NOSTR));
	CHECK(call(CGET, 0, nchan, 0) && ERR(NOSTR));
	CHECK(call(CHANCMD, SC_STAT, nchan, 0) && ERR(ILLPAR));
	if (nchan > limit) {
		CHECK(call(CPUT, 1, limit, 0) && ERR(NOSTR));
		CHECK(call(CGET, 0, limit, 0) && ERR(NOSTR));
	}
	return 1;
}

static int test_ring(void)
{
	int i, n, cap = size - 1, id = nbuf - 1, addr = pool + id * size;
	CHECK(fresh());
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 0);
	CHECK(call(CGET, 0, 0, 0x33) && ERR(SEMPTY));
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && ERR(SEMPTY));
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0x55) && OK() && cpu.a == 0 && cpu.y == 0);
	CHECK(call(CPUT, 0x42, 0, 0x33) && OK() && cpu.a == 0x42 && cpu.y == 0x33);
	CHECK(cpu.mem[ch(0) + CB_WR] == 0);
	CHECK(cpu.mem[ch(0) + CB_WR + CH_RECV] == 1);
	CHECK(cpu.mem[addr] == 0x42);
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && OK() && cpu.a == 0);
	CHECK(call(CGET, 0, 0, 0x33) && OK() && cpu.a == 0x42 && cpu.y == 0x33);
	CHECK(cpu.mem[ch(0) + CB_RD + CH_RECV] == 1);
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));

	/* wrap around several times with a varying fill level */
	for (n = 0; n < 4 * size; n++) {
		CHECK(call(CPUT, n, 0, 0) && OK());
		CHECK(call(CPUT, ~n, 0, 0) && OK());
		CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == (n & 255));
		CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == (~n & 255));
		CHECK(cpu.mem[ch(0) + CB_RD + CH_RECV] < size);
		CHECK(cpu.mem[ch(0) + CB_WR + CH_RECV] < size);
	}
	for (i = 0; i < cap; i++)
		CHECK(call(CPUT, i + 1, 0, 0) && OK());
	CHECK(call(CPUT, 0xee, 0, 0) && ERR(SFULL));
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && ERR(SFULL));
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == cap && cpu.y == 0);
	for (i = 0; i < cap; i++)
		CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == i + 1);
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));

	/* the send buffer was bypassed */
	CHECK(cpu.mem[ch(0) + CB_RD] == 0 && cpu.mem[ch(0) + CB_WR] == 0);

	/* a second channel is independent */
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 1);
	CHECK(call(CPUT, 7, 1, 0) && OK());
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));
	CHECK(call(CGET, 0, 1, 0) && OK() && cpu.a == 7);

	/* clear */
	CHECK(call(CPUT, 1, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_SSTAT, 0, 4) && OK());
	CHECK(call(CHANCMD, SC_CLR, 0, 0) && OK());
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));
	CHECK(call(CHANCMD, SC_ESTAT, 0, 0) && cpu.y == 0);
	return 1;
}

static int test_owned(void)
{
	int id = nbuf - 1, addr = pool + id * size, i;
	CHECK(fresh());
	CHECK(call(GETCHAN, 0, 0, 0) && OK());
	cpu.mem[ch(0) + CH_RECV + CB_TASK] = 5;
	CHECK(call(CPUT, 0x99, 0, 0) && OK());
	CHECK(cpu.mem[ch(0) + CB_WR] == 1 && cpu.mem[addr] == 0x99);
	CHECK(cpu.mem[ch(0) + CH_RECV + CB_WR] == 0);
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && ERR(SEMPTY));

	/* Exercise a 256-byte ring, including indexed page crossing. */
	setword(ch(0) + CH_RECV + CB_ADDR, LARGE + 3);
	cpu.mem[ch(0) + CH_RECV + CB_SIZE] = 0;
	cpu.mem[ch(0) + CH_RECV + CB_RD] = 0x10;
	cpu.mem[ch(0) + CH_RECV + CB_WR] = 0xff;
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 0xef && cpu.y == 0);
	cpu.mem[ch(0) + CH_RECV + CB_TASK] = 0xff;
	CHECK(call(CPUT, 0x77, 0, 0) && OK());
	CHECK(cpu.mem[ch(0) + CH_RECV + CB_WR] == 0);
	CHECK(cpu.mem[LARGE + 3 + 0xff] == 0x77);
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 0xf0 && cpu.y == 0);
	cpu.mem[ch(0) + CH_RECV + CB_RD] = 0xff;
	CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == 0x77);
	CHECK(cpu.mem[ch(0) + CH_RECV + CB_RD] == 0);
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));
	cpu.mem[ch(0) + CH_RECV + CB_RD] = 0x11;
	cpu.mem[ch(0) + CH_RECV + CB_WR] = 0x10;
	CHECK(call(CPUT, 1, 0, 0) && ERR(SFULL));
	cpu.mem[ch(0) + CH_RECV + CB_RD] = 0;
	cpu.mem[ch(0) + CH_RECV + CB_WR] = 0xff;
	CHECK(call(CPUT, 1, 0, 0) && ERR(SFULL));
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 255 && cpu.y == 0);
	/* A non-power-of-two length wraps at its actual boundary. */
	cpu.mem[ch(0) + CH_RECV + CB_SIZE] = 7;
	cpu.mem[ch(0) + CH_RECV + CB_RD] = 5;
	cpu.mem[ch(0) + CH_RECV + CB_WR] = 6;
	CHECK(call(CPUT, 0x88, 0, 0) && OK());
	CHECK(cpu.mem[ch(0) + CH_RECV + CB_WR] == 0);
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 2 && cpu.y == 0);
	CHECK(call(CGET, 0, 0, 0) && OK());
	CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == 0x88);

	cpu.mem[ch(0) + CH_RECV + CB_SIZE] = 0;
	CHECK(call(CHANCMD, SC_CLR, 0, 0) && OK());
	for (i = 0; i < 255; i++)
		CHECK(call(CPUT, i, 0, 0) && OK());
	CHECK(call(CPUT, 42, 0, 0) && ERR(SFULL));
	CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 255 && cpu.y == 0);
	for (i = 0; i < 255; i++)
		CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == i);
	CHECK(call(CPUT, 0x42, 0, 0) && OK());
	CHECK(call(CGET, 0, 0, 0) && OK() && cpu.a == 0x42);
	CHECK(call(CGET, 0, 0, 0) && ERR(SEMPTY));
	return 1;
}

static int test_cmds(void)
{
	int id = nbuf - 1, i;
	signals = 0;
	CHECK(fresh());
	CHECK(call(CHANCMD, 0x55, 0, 0) && ERR(ILLPAR));
	CHECK(call(GETCHAN, 0, 0, 0) && OK());
	CHECK(call(CHANCMD, 0x55, 0, 0) && ERR(NOTIMP));
	CHECK(call(CHANCMD, SC_RWCNT, 0, 0) && OK() && cpu.a == 1 && cpu.y == 1);
	CHECK(call(CHANCMD, SC_REG_RD, 0, 0) && OK() && cpu.a == 0);
	CHECK(call(CHANCMD, SC_REG_WR, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_REG_WR, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_RWCNT, 0, 0) && OK() && cpu.a == 3 && cpu.y == 2);
	cpu.mem[ch(0) + CH_CNTR] = 255;
	CHECK(call(CHANCMD, SC_REG_RD, 0, 0) && ERR(NOTIMP));
	cpu.mem[ch(0) + CH_CNTR] = 2;
	CHECK(call(CHANCMD, SC_EOF, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_EOF, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_EOF, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_EOF, 0, 0) && ERR(NOTIMP));
	CHECK(cpu.mem[ch(0) + CH_CNTW] == 0);
	CHECK(call(CGET, 0, 0, 0) && ERR(EOF_ERR));
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && ERR(EOF_ERR));
	CHECK(call(CPUT, 3, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_NUL, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && OK() && cpu.a == 0);
	CHECK(call(CHANCMD, SC_NUL, 0, 0) && OK());
	CHECK(call(CPUT, 3, 0, 0) && ERR(NOSTR)); /* released: no users */

	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 0);
	CHECK(check_new(0, id));
	CHECK(call(CHANCMD, SC_NUL, 0, 0) && OK());
	CHECK(call(CPUT, 3, 0, 0) && ERR(NUL));
	CHECK(call(CHANCMD, SC_STAT, 0, 0) && ERR(NUL));
	CHECK(call(CHANCMD, SC_FRE, 0, 0) && ERR(NOTIMP)); /* no reader to drop */
	CHECK(call(CHANCMD, SC_FRE, 0, 0) && ERR(ILLPAR));

	/* error state bits */
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 0);
	CHECK(call(CHANCMD, SC_SSTAT, 0, 0x05) && OK());
	CHECK(call(CHANCMD, SC_SSTAT, 0, 0x30) && OK());
	CHECK(call(CHANCMD, SC_ESTAT, 0, 0) && cpu.y == 0x35);
	CHECK(call(CHANCMD, SC_CSTAT, 0, 0x01) && OK());
	CHECK(call(CHANCMD, SC_ESTAT, 0, 0) && cpu.y == 0x34);

	/* foreground pid */
	CHECK(call(CHANCMD, SC_GETFGPID, 0, 0) && OK() && cpu.y == 0xff);
	CHECK(call(CHANCMD, SC_FGSIG, 0, 9) && OK() && signals == 0);
	cpu.mem[ACTTASK] = 3;
	CHECK(call(CHANCMD, SC_FGPID, 0, 7) && OK());
	CHECK(call(CHANCMD, SC_GETFGPID, 0, 0) && OK() && cpu.y == 7);
	CHECK(call(CHANCMD, SC_FGPID, 0, 8) && OK());
	CHECK(call(CHANCMD, SC_GETFGPID, 0, 0) && cpu.y == 7);
	cpu.mem[ACTTASK] = 7;
	CHECK(call(CHANCMD, SC_FGPID, 0, 8) && OK());
	CHECK(call(CHANCMD, SC_GETFGPID, 0, 0) && cpu.y == 8);
	CHECK(call(CHANCMD, SC_FGSIG, 0, 9) && OK() && signals == 1);
	CHECK(signal_pid == 8 && signal_mask == 9);

	/* a new channel starts clean */
	CHECK(call(CHANCMD, SC_FRE, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_FRE, 0, 0) == 1);
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 0);
	CHECK(call(CHANCMD, SC_ESTAT, 0, 0) && cpu.y == 0);
	CHECK(call(CHANCMD, SC_GETFGPID, 0, 0) && cpu.y == 0xff);
	for (i = 0; i < 2; i++)
		CHECK(call(CHANCMD, SC_NUMBYTES, 0, 0) && OK() && cpu.a == 0);
	return 1;
}

static int test_free_task_owned(void)
{
	int limit = nbuf, i;
	CHECK(fresh());
	CHECK(call(GETCHAN, 0, 0, 0) && OK());
	/* send buffer replaced by a task buffer: only the kernel one is freed */
	cpu.mem[ch(0) + CB_TASK] = 4;
	CHECK(call(CHANCMD, SC_FRE, 0, 0) && OK());
	CHECK(call(CHANCMD, SC_FRE, 0, 0) == 1);
	CHECK(call(GETCHAN, 0, 0, 0) && OK() && cpu.x == 0);
	CHECK(check_new(0, nbuf - 1));
	if (nchan < nbuf) limit = nchan;
	for (i = 1; i < limit; i++)
		CHECK(call(GETCHAN, 0, 0, 0) && OK());
	return 1;
}

static int run_all(void)
{
	int pass;
	for (pass = 0; pass < 2; pass++) {
		initial_i = pass ? C6502_I : 0;
		CHECK(test_alloc());
		CHECK(test_ring());
		CHECK(test_owned());
		CHECK(test_cmds());
		CHECK(test_free_task_owned());
	}
	return 1;
}

int main(int argc, char **argv)
{
	FILE *f;
	size_t n;
	if (argc != 5 || !(f = fopen(argv[1], "rb"))) return 2;
	n = fread(cpu.mem + BASE, 1, 0x1000, f);
	fclose(f);
	nchan = atoi(argv[2]); nbuf = atoi(argv[3]); size = atoi(argv[4]);
	pool = word(BASE + 21); chans = word(BASE + 23);
	if (!n || word(BASE + 25) != nchan || word(BASE + 27) != nbuf ||
	    word(BASE + 29) != size || !run_all()) return 1;
	printf("PASS channels %s\n", argv[1]);
	return 0;
}
