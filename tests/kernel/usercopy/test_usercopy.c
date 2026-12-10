/* Tests for copyfromuser/copytouser (kernel/usercopy.a65) per architecture. */
#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	BASE = 0x2000, STOP = 0xffef, FROM = BASE, TO = BASE + 3,
	ZP_SRC = 0x80, ZP_TRG = 0x82,
	TASKTAB = 0x300, ENVTAB = 0x400, TT_ENV = 9, TT_SLEN = 14,
	TE_SLEN = 14, TE_MMU = 1,
	MMUREG = 0xeff1, BANKREG = 0xfff0, MAP_SYS = 0xe0, MAP_USER = 0x8c,
	E_ILLPAR = 0xfd, KBUF = 0x0800,
	USER_PAGE_BASE = 0x20, NPAGES = 256
};

static Sim6502 c;
static unsigned char image[0x1000];
static size_t image_len;
static const char *arch;
static int is_csa, is_8x96;

/* csa65: MMU page 1 window at $1000 */
static unsigned char phys[NPAGES][0x1000];
static int window_page;
/* cbm8x96: bank of $8000-$ffff not currently mapped */
static unsigned char other_bank[0x8000];
static int cur_map;
static int fault;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "  %s:%d: %s\n", __func__, __LINE__, #expr); \
	return 0; \
} } while (0)

static void sync_window(void)
{
	memcpy(phys[window_page], c.mem + 0x1000, 0x1000);
}

static void after_step(void)
{
	if (is_csa && c.mem[MMUREG] != window_page) {
		sync_window();
		window_page = c.mem[MMUREG];
		memcpy(c.mem + 0x1000, phys[window_page], 0x1000);
	}
	if (is_8x96 && c.mem[BANKREG] != cur_map) {
		unsigned char tmp[0x8000];
		int map = c.mem[BANKREG];
		if (map != MAP_SYS && map != MAP_USER) fault = 1;
		memcpy(tmp, c.mem + 0x8000, 0x8000);
		memcpy(c.mem + 0x8000, other_bank, 0x8000);
		memcpy(other_bank, tmp, 0x8000);
		cur_map = c.mem[BANKREG] = map;
	}
	/* user map must only be active with interrupts disabled */
	if (is_8x96 && cur_map == MAP_USER && !(c.p & C6502_I)) fault = 1;
}

static int call(int entry, int count, int task)
{
	unsigned long start = c.steps;
	c.a = 0; c.x = task; c.y = count; c.p = C6502_U;
	c.sp = 0xfd;
	c.mem[0x1ff] = (STOP - 1) >> 8;
	c.mem[0x1fe] = (STOP - 1) & 255;
	c.pc = entry;
	while (c.pc != STOP && c.steps - start < 100000 && !fault) {
		unsigned pc = c.pc;
		int error = sim6502_step(&c);
		if (error) {
			fprintf(stderr, "  unsupported opcode $%02x at $%04x\n",
				error - 1, pc);
			return 0;
		}
		after_step();
	}
	if (c.pc != STOP || c.sp != 0xff || fault || (c.p & C6502_I) ||
	    (is_8x96 && cur_map != MAP_SYS)) {
		fprintf(stderr, "  call pc=$%04x sp=$%02x fault=%d steps=%lu\n",
			c.pc, c.sp, fault, c.steps - start);
		return 0;
	}
	return 1;
}

static void set_ptr(int zp, int addr)
{
	c.mem[zp] = addr & 255;
	c.mem[zp + 1] = addr >> 8;
}

/* pointers into the simulated user space, for the arch under test */
static unsigned char *user(int env, int addr)
{
	if (is_csa)
		return &phys[USER_PAGE_BASE + env + (addr >> 12)][addr & 0xfff];
	if (is_8x96 && env)
		return &other_bank[addr - 0x8000];
	return &c.mem[addr];
}

static int setup(void)
{
	int e;
	memset(&c, 0, sizeof c);
	memset(phys, 0, sizeof phys);
	memset(other_bank, 0, sizeof other_bank);
	memcpy(c.mem + BASE, image, image_len);
	window_page = is_csa ? USER_PAGE_BASE : 0xf0;
	c.mem[MMUREG] = window_page;
	c.mem[0x500] = 0;
	cur_map = MAP_SYS;
	c.mem[BANKREG] = MAP_SYS;
	fault = 0;
	/* task 0 and 14 use env 0 (offset 0) resp. env at offset 14 */
	for (e = 0; e < 2; e++) {
		int b;
		c.mem[TASKTAB + e * TT_SLEN + TT_ENV] = e * TE_SLEN;
		if (is_csa)
			for (b = 0; b < 12; b++)
				c.mem[ENVTAB + e * TE_SLEN + TE_MMU + b] =
					USER_PAGE_BASE + e * TE_SLEN + b;
	}
	if (is_8x96) {
		/* env 0 is the system env, env 1 is the user bank */
		c.mem[TASKTAB + 0 * TT_SLEN + TT_ENV] = 0;
		c.mem[TASKTAB + 1 * TT_SLEN + TT_ENV] = 1;
	}
	return 1;
}

static int addr_user(void)
{
	return is_8x96 ? 0x8900 : 0x4000;
}

/* task number and env offset of the "user" environment */
#define USER_TASK	TT_SLEN
static int user_env(void)
{
	return is_csa ? TE_SLEN : 1;
}

static int roundtrip(int count)
{
	int i, n = count ? count : 256, ua = addr_user();
	unsigned char *u;
	CHECK(setup());
	u = user(user_env(), ua);
	for (i = 0; i < 300; i++) u[i] = 0xff;
	for (i = 0; i < n; i++) c.mem[KBUF + i] = (i * 7 + 3) & 255;
	c.mem[KBUF + n] = 0x5a;

	/* kernel -> user */
	set_ptr(ZP_SRC, KBUF);
	set_ptr(ZP_TRG, ua);
	CHECK(call(TO, count, USER_TASK));
	CHECK(!(c.p & C6502_C));
	if (is_csa) CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	u = user(user_env(), ua);
	if (is_csa) sync_window();
	for (i = 0; i < n; i++) CHECK(u[i] == ((i * 7 + 3) & 255));
	CHECK(u[n] == 0xff);
	CHECK(c.mem[KBUF + n] == 0x5a);

	/* user -> kernel */
	memset(c.mem + KBUF, 0, 300);
	set_ptr(ZP_SRC, ua);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, count, USER_TASK));
	CHECK(!(c.p & C6502_C));
	if (is_csa) CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	for (i = 0; i < n; i++) CHECK(c.mem[KBUF + i] == ((i * 7 + 3) & 255));
	CHECK(c.mem[KBUF + n] == 0);
	return 1;
}

static int small(void) { return roundtrip(5); }
static int single(void) { return roundtrip(1); }
static int full256(void) { return roundtrip(0); }
static int max255(void) { return roundtrip(255); }

/* env 0 must not be affected by the user env copy */
static int other_env(void)
{
	int i, ua = addr_user();
	CHECK(setup());
	/* task 0: csa env 0 (pages 0x20..), 8x96 system env (same bank) */
	for (i = 0; i < 16; i++) c.mem[KBUF + i] = 0x40 + i;
	set_ptr(ZP_SRC, KBUF);
	set_ptr(ZP_TRG, ua);
	CHECK(call(TO, 16, 0));
	CHECK(!(c.p & C6502_C));
	if (is_csa) sync_window();
	for (i = 0; i < 16; i++) CHECK(*user(0, ua + i) == 0x40 + i);
	if (is_csa || is_8x96)
		for (i = 0; i < 16; i++) CHECK(*user(user_env(), ua + i) == 0);
	memset(c.mem + KBUF, 0, 16);
	set_ptr(ZP_SRC, ua);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 16, 0));
	for (i = 0; i < 16; i++) CHECK(c.mem[KBUF + i] == 0x40 + i);
	return 1;
}

/* csa65: copies crossing 4k block borders use the next mapped block */
static int cross_block(void)
{
	int i;
	CHECK(setup());
	for (i = 0; i < 16; i++) phys[USER_PAGE_BASE + TE_SLEN][0xff0 + i] = 0x10 + i;
	for (i = 0; i < 16; i++) phys[USER_PAGE_BASE + TE_SLEN + 1][i] = 0x80 + i;
	set_ptr(ZP_SRC, 0x0ff0);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 32, USER_TASK));
	CHECK(!(c.p & C6502_C));
	CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	for (i = 0; i < 16; i++) {
		CHECK(c.mem[KBUF + i] == 0x10 + i);
		CHECK(c.mem[KBUF + 16 + i] == 0x80 + i);
	}
	for (i = 0; i < 32; i++) c.mem[KBUF + i] = 0xc0 + i;
	set_ptr(ZP_SRC, KBUF);
	set_ptr(ZP_TRG, 0x1ff0);
	CHECK(call(TO, 32, USER_TASK));
	CHECK(!(c.p & C6502_C));
	CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	sync_window();
	for (i = 0; i < 16; i++) {
		CHECK(phys[USER_PAGE_BASE + TE_SLEN + 1][0xff0 + i] == 0xc0 + i);
		CHECK(phys[USER_PAGE_BASE + TE_SLEN + 2][i] == 0xd0 + i);
	}
	/* a final byte at the end of block 11 is fine, the next is not */
	set_ptr(ZP_SRC, 0xbff0);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 16, USER_TASK));
	CHECK(!(c.p & C6502_C));
	set_ptr(ZP_SRC, 0xbff0);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 32, USER_TASK));
	CHECK((c.p & C6502_C) && c.a == E_ILLPAR);
	CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	return 1;
}

/* csa65: addresses outside the mapped user area are rejected */
static int illegal(void)
{
	CHECK(setup());
	set_ptr(ZP_SRC, 0xc000);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 4, USER_TASK));
	CHECK((c.p & C6502_C) && c.a == E_ILLPAR);
	CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	set_ptr(ZP_SRC, KBUF);
	set_ptr(ZP_TRG, 0xf000);
	CHECK(call(TO, 4, USER_TASK));
	CHECK((c.p & C6502_C) && c.a == E_ILLPAR);
	CHECK(c.mem[MMUREG] == USER_PAGE_BASE);
	return 1;
}

/* cbm8x96: same addresses are different memory in system and user bank */
static int banks(void)
{
	int i;
	CHECK(setup());
	for (i = 0; i < 8; i++) {
		c.mem[0x8900 + i] = 0x11;		/* RAM1 */
		other_bank[0x900 + i] = 0x22;		/* RAM0 */
		c.mem[KBUF + i] = 0x30 + i;
	}
	set_ptr(ZP_SRC, 0x8900);
	set_ptr(ZP_TRG, KBUF);
	CHECK(call(FROM, 8, USER_TASK));
	for (i = 0; i < 8; i++) CHECK(c.mem[KBUF + i] == 0x22);
	set_ptr(ZP_SRC, KBUF);
	set_ptr(ZP_TRG, 0x8900);
	CHECK(call(TO, 8, USER_TASK));
	for (i = 0; i < 8; i++) {
		CHECK(c.mem[0x8900 + i] == 0x11);
		CHECK(other_bank[0x900 + i] == 0x22);
	}
	return 1;
}

typedef int (*test_fn)(void);
enum { FLAT = 1, CSA = 2, X96 = 4 };
struct test { const char *name; test_fn fn; int archs; };

static const struct test tests[] = {
	{ "small", small, FLAT | CSA | X96 },
	{ "single byte", single, FLAT | CSA | X96 },
	{ "256 bytes (count 0)", full256, FLAT | CSA | X96 },
	{ "255 bytes", max255, FLAT | CSA | X96 },
	{ "other env", other_env, CSA | X96 },
	{ "cross block", cross_block, CSA },
	{ "illegal address", illegal, CSA },
	{ "bank switching", banks, X96 },
};

int main(int argc, char **argv)
{
	size_t i;
	int failed = 0, mask;
	FILE *f;
	if (argc != 3) {
		fprintf(stderr, "usage: %s arch image.bin\n", argv[0]);
		return 2;
	}
	arch = argv[1];
	is_csa = !strcmp(arch, "csa65");
	is_8x96 = !strcmp(arch, "cbm8x96");
	mask = is_csa ? CSA : is_8x96 ? X96 : FLAT;
	f = fopen(argv[2], "rb");
	if (!f) { perror(argv[2]); return 2; }
	image_len = fread(image, 1, sizeof image, f);
	fclose(f);
	for (i = 0; i < sizeof tests / sizeof *tests; i++) {
		const struct test *t = &tests[i];
		if (!(t->archs & mask))
			continue;
		if (t->fn()) printf("ok   %s: %s\n", arch, t->name);
		else { printf("FAIL %s: %s\n", arch, t->name); failed++; }
	}
	return failed != 0;
}
