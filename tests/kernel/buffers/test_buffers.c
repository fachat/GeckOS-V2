#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	BASE = 0x2000, BSS = 0x4000, STOP = 0xffef,
	INIT = BASE, GET = BASE + 3, FREE = BASE + 6, ADDR = BASE + 9,
	ILLPAR = 253, NOMEM = 252
};

static Sim6502 cpu;
static int initial_i;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "%s:%d: %s (A=%02x X=%02x Y=%02x P=%02x)\n", \
		__func__, __LINE__, #expr, cpu.a, cpu.x, cpu.y, cpu.p); \
	return 0; \
} } while (0)

static int word(unsigned addr)
{
	return cpu.mem[addr] | (cpu.mem[addr + 1] << 8);
}

static int call(int entry, int x)
{
	unsigned long start = cpu.steps;
	cpu.a = 0x55;
	cpu.x = x;
	cpu.y = 0x77;
	cpu.p = C6502_U | initial_i;
	cpu.sp = 0xfd;
	cpu.mem[0x1ff] = (STOP - 1) >> 8;
	cpu.mem[0x1fe] = (STOP - 1) & 255;
	cpu.pc = entry;
	while (cpu.pc != STOP && cpu.steps - start < 100000) {
		unsigned pc = cpu.pc;
		int err = sim6502_step(&cpu);
		if (err) {
			fprintf(stderr, "unsupported opcode $%02x at $%04x\n", err - 1, pc);
			return 0;
		}
		if ((cpu.p & C6502_I) != initial_i) {
			fprintf(stderr, "interrupt state changed at $%04x\n", pc);
			return 0;
		}
	}
	return cpu.pc == STOP && cpu.sp == 0xff &&
		(cpu.p & C6502_I) == initial_i;
}

static int exercise(int count, int size)
{
	int ids[256], addresses[256], valid[256] = {0}, used[256] = {0};
	int i, invalid = -1, pool = word(BASE + 12), low = 0xffff, high = 0;
	unsigned int seed = 0x1234;
	CHECK(word(BASE + 14) == count && word(BASE + 16) == size);
	memset(cpu.mem + BSS, 0xa5, 0x3000);
	CHECK(call(INIT, 0) && !(cpu.p & C6502_C));
	for (i = 0; i < count; i++) {
		int addr, j;
		CHECK(call(GET, 0) && !(cpu.p & C6502_C));
		ids[i] = cpu.x;
		CHECK(ids[i] == count - 1 - i);
		valid[cpu.x] = 1;
		for (j = 0; j < i; j++) CHECK(ids[i] != ids[j]);
		CHECK(call(ADDR, ids[i]) && !(cpu.p & C6502_C) && cpu.x == ids[i]);
		addr = cpu.a | cpu.y << 8;
		addresses[ids[i]] = addr;
		CHECK(addr == pool + ids[i] * size);
		CHECK(addr >= pool && addr + size <= pool + count * size);
		CHECK((addr - pool) % size == 0);
		if (addr < low) low = addr;
		if (addr > high) high = addr;
		for (j = 0; j < size; j++) cpu.mem[addr + j] = (unsigned char)(i + 1);
	}
	CHECK(low == pool && high == pool + (count - 1) * size);
	for (i = 0; i < 256; i++)
		if (!valid[i]) { invalid = i; break; }
	CHECK(call(GET, 0) && (cpu.p & C6502_C) && cpu.a == NOMEM);
	if (count > 1) {
		CHECK(call(FREE, ids[0]) && !(cpu.p & C6502_C));
		CHECK(call(FREE, ids[count - 1]) && !(cpu.p & C6502_C));
		CHECK(call(GET, 0) && !(cpu.p & C6502_C) && cpu.x == ids[0]);
		CHECK(call(GET, 0) && !(cpu.p & C6502_C) && cpu.x == ids[count - 1]);
	}
	for (i = 0; i < count; i++) {
		int j, addr;
		CHECK(call(ADDR, ids[i]) && !(cpu.p & C6502_C));
		addr = cpu.a | cpu.y << 8;
		for (j = 0; j < size; j++) CHECK(cpu.mem[addr + j] == (unsigned char)(i + 1));
	}
	CHECK(call(FREE, ids[count / 2]) && !(cpu.p & C6502_C) && cpu.x == ids[count / 2]);
	CHECK(call(FREE, ids[count / 2]) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
	CHECK(call(GET, 0) && !(cpu.p & C6502_C) && cpu.x == ids[count / 2]);
	if (invalid >= 0) {
		CHECK(call(FREE, invalid) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
		CHECK(call(ADDR, invalid) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
	}
	initial_i = C6502_I;
	CHECK(call(FREE, ids[0]) && !(cpu.p & C6502_C));
	CHECK(call(GET, 0) && !(cpu.p & C6502_C) && cpu.x == ids[0]);
	CHECK(call(ADDR, ids[0]) && !(cpu.p & C6502_C));
	CHECK(call(INIT, 0) && !(cpu.p & C6502_C));
	for (i = 0; i < count; i++)
		CHECK(call(GET, 0) && !(cpu.p & C6502_C));
	CHECK(call(GET, 0) && (cpu.p & C6502_C) && cpu.a == NOMEM);
	CHECK(call(FREE, ids[0]) && !(cpu.p & C6502_C));
	CHECK(call(FREE, ids[0]) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
	if (invalid >= 0) {
		CHECK(call(FREE, invalid) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
		CHECK(call(ADDR, invalid) && (cpu.p & C6502_C) && cpu.a == ILLPAR);
	}

	/* Compare a mixed sequence with an independent allocation model. */
	CHECK(call(INIT, 0) && !(cpu.p & C6502_C));
	for (i = 0; i < 3000; i++) {
		int id, j, any_free = 0;
		seed = seed * 1664525u + 1013904223u;
		initial_i = (seed & 2) ? C6502_I : 0;
		id = ids[(seed >> 8) % count];
		if (seed & 1) {
			for (j = 0; j < count; j++) any_free |= !used[ids[j]];
			CHECK(call(GET, 0));
			if (any_free) {
				int found = 0;
				CHECK(!(cpu.p & C6502_C));
				for (j = 0; j < count; j++) found |= ids[j] == cpu.x;
				CHECK(found && !used[cpu.x]);
				used[cpu.x] = 1;
				id = cpu.x;
				CHECK(call(ADDR, id) && !(cpu.p & C6502_C));
				CHECK((cpu.a | cpu.y << 8) == addresses[id]);
			} else {
				CHECK((cpu.p & C6502_C) && cpu.a == NOMEM);
			}
		} else {
			CHECK(call(FREE, id) && cpu.x == id);
			if (used[id]) {
				CHECK(!(cpu.p & C6502_C));
				used[id] = 0;
			} else {
				CHECK((cpu.p & C6502_C) && cpu.a == ILLPAR);
			}
		}
	}
	return 1;
}

int main(int argc, char **argv)
{
	FILE *f;
	size_t n;
	if (argc != 4 || !(f = fopen(argv[1], "rb"))) return 2;
	n = fread(cpu.mem + BASE, 1, 0x1000, f);
	fclose(f);
	if (!n || !exercise(atoi(argv[2]), atoi(argv[3]))) return 1;
	printf("PASS buffer pool %s\n", argv[1]);
	return 0;
}
