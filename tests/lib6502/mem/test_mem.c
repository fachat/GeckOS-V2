#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	DATA = 0x0300, BASE = 0x2000, HEAP = 0x6000, STOP = 0xffef,
	SBRK = 0xfff0, GETPID = 0xfff1, LOCK = 0xfff2, UNLOCK = 0xfff3,
	INIT = BASE, MALLOC = BASE + 3, FREE = BASE + 6, REALLOC = BASE + 9,
	CLEAN = BASE + 12, CLEAN_EXCEPT = BASE + 15,
	NOMEM = 252, ILLADDR = 192
};

typedef struct {
	Sim6502 cpu;
	int end, limit, extra, fail_growth, pid, locked, locks, unlocks, growths;
	int fault;
} Machine;

static unsigned char image[2][HEAP - BASE];
static size_t image_len[2];
static unsigned char data_image[2][BASE - DATA];
static size_t data_len[2];
static int variant;
static Machine m;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "  %s:%d: %s\n", __func__, __LINE__, #expr); return 0; \
} } while (0)

static int call(int entry, int a, int y, int x)
{
	Sim6502 *c = &m.cpu;
	unsigned long start = c->steps;
	c->a = a; c->y = y; c->x = x; c->p = C6502_U;
	c->sp = 0xfd;
	c->mem[0x1ff] = (STOP - 1) >> 8;
	c->mem[0x1fe] = (STOP - 1) & 255;
	c->pc = entry;
	while (c->pc != STOP && c->steps - start < 2000000 && !m.fault) {
		switch (c->pc) {
		case SBRK:
			if (c->p & C6502_C) {
				m.growths++;
				if (m.fail_growth || c->a > m.limit) {
					c->p |= C6502_C;
					sim6502_rts(c);
					continue;
				}
				if (c->a > m.end) m.end = c->a;
				if (m.extra && m.end + m.extra <= m.limit)
					m.end += m.extra;
			}
			c->a = m.end;
			c->p &= ~C6502_C;
			sim6502_rts(c);
			continue;
		case GETPID:
			c->x = m.pid;
			sim6502_rts(c);
			continue;
		case LOCK:
			if (m.locked || c->a != 1) m.fault = 1;
			m.locked++; m.locks++;
			sim6502_rts(c);
			continue;
		case UNLOCK:
			if (m.locked != 1 || c->a != 1) m.fault = 1;
			m.locked--; m.unlocks++;
			sim6502_rts(c);
			continue;
		default: {
			unsigned pc = c->pc;
			int error = sim6502_step(c);
			if (error) {
				fprintf(stderr, "  unsupported opcode $%02x at $%04x\n",
					error - 1, pc);
				m.fault = 1;
			}
		}
		}
	}
	if (c->pc != STOP || c->sp != 0xff || m.locked || m.fault) {
		fprintf(stderr, "  call $%04x: pc=$%04x sp=$%02x lock=%d fault=%d steps=%lu\n",
			entry, c->pc, c->sp, m.locked, m.fault, c->steps - start);
		m.fault = 1;
		return 0;
	}
	return 1;
}

static int setup(int end, int limit)
{
	memset(&m, 0, sizeof m);
	memcpy(m.cpu.mem + BASE, image[variant], image_len[variant]);
	memcpy(m.cpu.mem + DATA, data_image[variant], data_len[variant]);
	m.end = end; m.limit = limit; m.pid = 7;
	return call(INIT, 0, 0, 0);
}
static int alloc(int size)
{
	if (!call(MALLOC, size & 255, size >> 8, 0)) return -2;
	if (m.cpu.p & C6502_C) return -1;
	return m.cpu.a | (m.cpu.y << 8);
}
static int release(int address)
{
	return call(FREE, address & 255, address >> 8, 0) &&
		!(m.cpu.p & C6502_C);
}
static int resize(int address, int size)
{
	m.cpu.mem[0x40] = size;
	m.cpu.mem[0x41] = size >> 8;
	if (!call(REALLOC, address & 255, address >> 8, 0x40)) return -2;
	if (m.cpu.p & C6502_C) return -1;
	return m.cpu.a | (m.cpu.y << 8);
}
static int word_at(int address)
{
	return m.cpu.mem[address] | m.cpu.mem[address + 1] << 8;
}
static int heap_ok(void)
{
	int p = HEAP, n, steps = 0;
	while (p != 0xffff) {
		if (p < HEAP || p + 8 > m.end * 256 || ++steps > 4096 ||
		    word_at(p + 2) != 0xaf98 || m.cpu.mem[p + 7] > 1)
			return 0;
		n = word_at(p);
		if (n != 0xffff && (n <= p || n + 8 > m.end * 256 ||
				       p + 8 + word_at(p + 4) > n))
			return 0;
		if (p + 8 + word_at(p + 4) > m.end * 256) return 0;
		p = n;
	}
	return m.locks == m.unlocks && !m.locked && !m.fault;
}

static int basic(void)
{
	int a, b;
	CHECK(setup(0x62, 0x62));
	a = alloc(24); b = alloc(40);
	CHECK(a >= HEAP + 8 && b >= a + 24);
	memset(m.cpu.mem + a, 0x5a, 24);
	memset(m.cpu.mem + b, 0xa5, 40);
	CHECK(heap_ok());
	CHECK(release(a)); CHECK(release(b));
	CHECK(heap_ok());
	CHECK(alloc(0x1f8) == HEAP + 8);
	CHECK(alloc(1) == -1 && m.cpu.a == NOMEM);
	CHECK(heap_ok());
	return 1;
}
static int split_boundaries(void)
{
	int a, b;
	CHECK(setup(0x62, 0x62));
	a = alloc(0x1f8 - 16);
	CHECK(a == HEAP + 8);
	b = alloc(8);
	CHECK(b == a + 0x1f8 - 16 + 8);
	CHECK(release(b)); CHECK(release(a)); CHECK(heap_ok());
	a = alloc(0x1f8 - 15);
	CHECK(a == HEAP + 8);
	/* Fifteen spare bytes cannot hold another header and eight bytes. */
	CHECK(alloc(8) == -1);
	CHECK(release(a)); CHECK(heap_ok());
	return 1;
}
static int fragmentation(void)
{
	int a, b, c;
	CHECK(setup(0x62, 0x62));
	a = alloc(80); b = alloc(80); c = alloc(80);
	CHECK(a > 0 && b > 0 && c > 0);
	CHECK(release(b)); CHECK(release(a)); CHECK(release(c));
	CHECK(heap_ok()); CHECK(alloc(0x1f8) == HEAP + 8);
	return 1;
}
static int repeated(void)
{
	int i, a, b, c;
	CHECK(setup(0x62, 0x62));
	for (i = 0; i < 500; i++) {
		a = alloc(7); b = alloc(51); c = alloc(19);
		CHECK(a > 0 && b > 0 && c > 0);
		CHECK(release(b)); CHECK(release(a)); CHECK(release(c));
		CHECK(heap_ok());
	}
	CHECK(alloc(0x1f8) == HEAP + 8);
	return 1;
}
static int errors_and_owners(void)
{
	int a;
	CHECK(setup(0x62, 0x62));
	a = alloc(32); CHECK(a > 0);
	m.pid = 8;
	CHECK(!release(a) && m.cpu.a == ILLADDR);
	CHECK(resize(a, 16) == -1 && m.cpu.a == ILLADDR);
	m.pid = 7;
	CHECK(!release(a + 1) && m.cpu.a == ILLADDR);
	CHECK(release(a));
	CHECK(!release(a) && m.cpu.a == ILLADDR);
	CHECK(heap_ok());
	return 1;
}
static int realloc_shrink(void)
{
	int a, b, i;
	CHECK(setup(0x64, 0x64));
	a = alloc(300); CHECK(a > 0);
	for (i = 0; i < 300; i++) m.cpu.mem[a + i] = i ^ (i >> 8);
	b = resize(a, 80); CHECK(b == a);
	/* For i < 80, the original pattern i ^ (i >> 8) equals i. */
	for (i = 0; i < 80; i++) CHECK(m.cpu.mem[b + i] == (unsigned char)i);
	CHECK(alloc(200) > 0); CHECK(heap_ok());
	return 1;
}
static int realloc_grow(void)
{
	int a, b, i;
	CHECK(setup(0x68, 0x68));
	a = alloc(300); CHECK(a > 0);
	CHECK(alloc(40) > 0);
	for (i = 0; i < 300; i++) m.cpu.mem[a + i] = i ^ (i >> 8);
	b = resize(a, 500); CHECK(b > 0 && b != a);
	for (i = 0; i < 300; i++)
		CHECK(m.cpu.mem[b + i] == (unsigned char)(i ^ (i >> 8)));
	CHECK(release(b)); CHECK(heap_ok());
	return 1;
}
static int realloc_page_boundary(void)
{
	int a, b, i;
	CHECK(setup(0x66, 0x66));
	a = alloc(256); CHECK(a > 0);
	CHECK(alloc(40) > 0);
	for (i = 0; i < 256; i++) m.cpu.mem[a + i] = i ^ 0xa5;
	b = resize(a, 300); CHECK(b > 0 && b != a);
	for (i = 0; i < 256; i++)
		CHECK(m.cpu.mem[b + i] == (unsigned char)(i ^ 0xa5));
	CHECK(release(b)); CHECK(heap_ok());
	return 1;
}
static int realloc_failure(void)
{
	int a, i;
	CHECK(setup(0x62, 0x62));
	a = alloc(100); CHECK(a > 0);
	for (i = 0; i < 100; i++) m.cpu.mem[a + i] = i;
	CHECK(resize(a, 0x500) == -1 && m.cpu.a == NOMEM);
	for (i = 0; i < 100; i++) CHECK(m.cpu.mem[a + i] == i);
	CHECK(release(a)); CHECK(heap_ok());
	return 1;
}
static int cleanup(void)
{
	int a, b, c;
	CHECK(setup(0x64, 0x64));
	a = alloc(50); b = alloc(50); CHECK(a > 0 && b > 0);
	m.pid = 8; c = alloc(50); CHECK(c > 0);
	CHECK(call(CLEAN_EXCEPT, b & 255, b >> 8, 7));
	m.pid = 7;
	CHECK(!release(a) && m.cpu.a == ILLADDR);
	CHECK(release(b));
	CHECK(call(CLEAN, 0, 0, 8));
	m.pid = 8;
	CHECK(!release(c) && m.cpu.a == ILLADDR);
	CHECK(heap_ok()); CHECK(alloc(0x3f8) == HEAP + 8);
	return 1;
}
static int grow_free_tail(void)
{
	int a;
	CHECK(setup(0x61, 0x62));
	a = alloc(400); CHECK(a > 0);
	CHECK(m.growths > 0 && m.end == 0x62);
	CHECK(heap_ok()); CHECK(release(a)); CHECK(heap_ok());
	return 1;
}
static int grow_extra_pages(void)
{
	int a, b, growths;
	CHECK(setup(0x61, 0x65));
	m.extra = 1;
	a = alloc(400); CHECK(a > 0);
	CHECK(m.growths > 0 && m.end >= 0x62);
	growths = m.growths;
	b = alloc(200); CHECK(b > 0 && m.growths == growths);
	CHECK(heap_ok()); CHECK(release(a)); CHECK(release(b)); CHECK(heap_ok());
	return 1;
}
static int grow_unaligned_tail(void)
{
	int a, b;
	CHECK(setup(0x61, 0x63));
	a = alloc(64); CHECK(a > 0);
	b = alloc(0x1d0); CHECK(b > 0);
	CHECK(m.growths > 0 && m.growths <= 2);
	CHECK(heap_ok()); CHECK(release(a)); CHECK(release(b)); CHECK(heap_ok());
	return 1;
}
static int grow_used_tail(void)
{
	int a, b;
	CHECK(setup(0x61, 0x65));
	a = alloc(0xf8); CHECK(a == HEAP + 8);
	b = alloc(80); CHECK(b >= a + 0xf8);
	CHECK(m.growths > 0); CHECK(heap_ok());
	CHECK(release(a)); CHECK(release(b)); CHECK(heap_ok());
	return 1;
}
static int growth_failures(void)
{
	int a;
	CHECK(setup(0x61, 0x62));
	m.fail_growth = 1;
	CHECK(alloc(300) == -1 && m.cpu.a == NOMEM);
	CHECK(heap_ok());
	m.fail_growth = 0;
	CHECK(alloc(0xffff) == -1 && m.cpu.a == NOMEM);
	CHECK(heap_ok());
	a = alloc(0xf8); CHECK(a > 0);
	CHECK(alloc(0x300) == -1 && m.cpu.a == NOMEM);
	CHECK(heap_ok()); CHECK(release(a)); CHECK(heap_ok());
	CHECK(alloc(0x1f8) == HEAP + 8);
	CHECK(m.end == 0x62); CHECK(heap_ok());
	return 1;
}

static int load(const char *path, unsigned char *image, size_t capacity,
		size_t *length, int allow_empty)
{
	FILE *f = fopen(path, "rb");
	int trailing;
	if (!f) { perror(path); return 0; }
	*length = fread(image, 1, capacity, f);
	trailing = fgetc(f);
	if (ferror(f) || (!allow_empty && !*length) || trailing != EOF) {
		fprintf(stderr, "%s: invalid or oversized image\n", path);
		fclose(f); return 0;
	}
	fclose(f); return 1;
}
int main(int argc, char **argv)
{
	static const struct { const char *name; int (*run)(void); int grow_only; } tests[] = {
		{"allocation and exhaustion", basic, 0},
		{"split boundaries", split_boundaries, 0},
		{"fragmentation and coalescing", fragmentation, 0},
		{"repeated allocation and free", repeated, 0},
		{"invalid pointers and owners", errors_and_owners, 0},
		{"realloc shrink", realloc_shrink, 0},
		{"realloc growth and data", realloc_grow, 0},
		{"realloc page boundary", realloc_page_boundary, 0},
		{"realloc failure preserves old block", realloc_failure, 0},
		{"process cleanup", cleanup, 0},
		{"grow free tail", grow_free_tail, 1},
		{"use extra granted pages", grow_extra_pages, 1},
		{"grow unaligned tail", grow_unaligned_tail, 1},
		{"grow used tail", grow_used_tail, 1},
		{"growth failure and overflow", growth_failures, 1}
	};
	unsigned i;
	int failures = 0;
	if (argc != 5 ||
	    !load(argv[1], image[0], sizeof image[0], &image_len[0], 0) ||
	    !load(argv[2], data_image[0], sizeof data_image[0], &data_len[0], 1) ||
	    !load(argv[3], image[1], sizeof image[1], &image_len[1], 0) ||
	    !load(argv[4], data_image[1], sizeof data_image[1], &data_len[1], 1)) {
		fprintf(stderr, "usage: %s fixed.bin fixed.data grow.bin grow.data\n", argv[0]);
		return 2;
	}
	for (variant = 0; variant < 2; variant++) {
		for (i = 0; i < sizeof tests / sizeof tests[0]; i++) {
			int ok;
			if (tests[i].grow_only && !variant) continue;
			ok = tests[i].run();
			printf("%s [%s] %s\n", ok ? "PASS" : "FAIL",
			       variant ? "grow" : "fixed", tests[i].name);
			failures += !ok;
		}
	}
	printf("%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
