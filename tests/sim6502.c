#include "sim6502.h"

static uint8_t fetch(Sim6502 *c) { return c->mem[c->pc++]; }
static uint16_t word(Sim6502 *c)
{
	uint8_t lo = fetch(c);
	return lo | (uint16_t)fetch(c) << 8;
}
static uint16_t zpword(Sim6502 *c, uint8_t p)
{
	return c->mem[p] | (uint16_t)c->mem[(uint8_t)(p + 1)] << 8;
}
static void push(Sim6502 *c, uint8_t v) { c->mem[0x100 | c->sp--] = v; }
static uint8_t pop(Sim6502 *c) { return c->mem[0x100 | ++c->sp]; }
static void nz(Sim6502 *c, uint8_t v)
{
	c->p = (c->p & ~(C6502_N | C6502_Z)) |
		(v ? 0 : C6502_Z) | (v & C6502_N);
}
static void cmp(Sim6502 *c, uint8_t a, uint8_t b)
{
	unsigned v = a - b;
	c->p = (c->p & ~C6502_C) | (a >= b ? C6502_C : 0);
	nz(c, v);
}
static void adc(Sim6502 *c, uint8_t b)
{
	unsigned sum = c->a + b + !!(c->p & C6502_C);
	c->p = (c->p & ~(C6502_C | C6502_V)) |
		(sum > 255 ? C6502_C : 0) |
		((~(c->a ^ b) & (c->a ^ sum) & 0x80) ? C6502_V : 0);
	c->a = sum;
	nz(c, c->a);
}
void sim6502_rts(Sim6502 *c)
{
	uint8_t lo = pop(c);
	c->pc = (lo | (uint16_t)pop(c) << 8) + 1;
}

int sim6502_step(Sim6502 *c)
{
	uint8_t op = fetch(c), v;
	uint16_t a;
	int8_t rel;
	c->steps++;
	/* This deliberately rejects decimal arithmetic rather than silently
	 * simulating it as binary. The allocator must run with D clear. */
	if ((c->p & C6502_D) &&
	    (op == 0x69 || op == 0x65 || op == 0x6d || op == 0x71 ||
	     op == 0xe9 || op == 0xe5 || op == 0xed || op == 0xfd || op == 0xf1))
		return op + 1;
#define LOAD(reg, value) do { c->reg = (value); nz(c, c->reg); } while (0)
#define BRANCH(cond) do { rel = (int8_t)fetch(c); if (cond) c->pc += rel; } while (0)
#define ZP fetch(c)
#define ABS word(c)
#define INDY ((uint16_t)(zpword(c, fetch(c)) + c->y))
	switch (op) {
	case 0xa9: LOAD(a, fetch(c)); break;
	case 0xa5: LOAD(a, c->mem[ZP]); break;
	case 0xb5: a = (uint8_t)(fetch(c) + c->x); LOAD(a, c->mem[a]); break;
	case 0xad: LOAD(a, c->mem[ABS]); break;
	case 0xbd: a = (uint16_t)(word(c) + c->x); LOAD(a, c->mem[a]); break;
	case 0xb1: LOAD(a, c->mem[INDY]); break;
	case 0xa2: LOAD(x, fetch(c)); break;
	case 0xa6: LOAD(x, c->mem[ZP]); break;
	case 0xae: LOAD(x, c->mem[ABS]); break;
	case 0xa0: LOAD(y, fetch(c)); break;
	case 0xa4: LOAD(y, c->mem[ZP]); break;
	case 0xac: LOAD(y, c->mem[ABS]); break;
	case 0xbc: a = (uint16_t)(word(c) + c->x); LOAD(y, c->mem[a]); break;
	case 0x85: a = ZP; c->mem[a] = c->a; break;
	case 0x8d: a = ABS; c->mem[a] = c->a; break;
	case 0x9d: a = (uint16_t)(word(c) + c->x); c->mem[a] = c->a; break;
	case 0x91: a = INDY; c->mem[a] = c->a; break;
	case 0x86: a = ZP; c->mem[a] = c->x; break;
	case 0x8e: a = ABS; c->mem[a] = c->x; break;
	case 0x84: a = ZP; c->mem[a] = c->y; break;
	case 0x8c: a = ABS; c->mem[a] = c->y; break;
	case 0x69: adc(c, fetch(c)); break;
	case 0x65: adc(c, c->mem[ZP]); break;
	case 0x6d: adc(c, c->mem[ABS]); break;
	case 0x71: adc(c, c->mem[INDY]); break;
	case 0xe9: adc(c, fetch(c) ^ 0xff); break;
	case 0xe5: adc(c, c->mem[ZP] ^ 0xff); break;
	case 0xed: adc(c, c->mem[ABS] ^ 0xff); break;
	case 0xfd: a = (uint16_t)(word(c) + c->x); adc(c, c->mem[a] ^ 0xff); break;
	case 0xf1: adc(c, c->mem[INDY] ^ 0xff); break;
	case 0xc9: cmp(c, c->a, fetch(c)); break;
	case 0xc5: cmp(c, c->a, c->mem[ZP]); break;
	case 0xcd: cmp(c, c->a, c->mem[ABS]); break;
	case 0xdd: a = (uint16_t)(word(c) + c->x); cmp(c, c->a, c->mem[a]); break;
	case 0xd1: cmp(c, c->a, c->mem[INDY]); break;
	case 0xe0: cmp(c, c->x, fetch(c)); break;
	case 0xe4: cmp(c, c->x, c->mem[ZP]); break;
	case 0xec: cmp(c, c->x, c->mem[ABS]); break;
	case 0xc0: cmp(c, c->y, fetch(c)); break;
	case 0xc4: cmp(c, c->y, c->mem[ZP]); break;
	case 0xcc: cmp(c, c->y, c->mem[ABS]); break;
	case 0x29: c->a &= fetch(c); nz(c, c->a); break;
	case 0x25: c->a &= c->mem[ZP]; nz(c, c->a); break;
	case 0x2d: c->a &= c->mem[ABS]; nz(c, c->a); break;
	case 0x3d: a = (uint16_t)(word(c) + c->x); c->a &= c->mem[a]; nz(c, c->a); break;
	case 0x31: c->a &= c->mem[INDY]; nz(c, c->a); break;
	case 0x05: c->a |= c->mem[ZP]; nz(c, c->a); break;
	case 0x11: c->a |= c->mem[INDY]; nz(c, c->a); break;
	case 0x0d: c->a |= c->mem[ABS]; nz(c, c->a); break;
	case 0x1d: a = (uint16_t)(word(c) + c->x); c->a |= c->mem[a]; nz(c, c->a); break;
	case 0x49: c->a ^= fetch(c); nz(c, c->a); break;
	case 0x24: v = c->mem[ZP]; goto bit;
	case 0x2c: v = c->mem[ABS];
	bit: c->p = (c->p & ~(C6502_N | C6502_V | C6502_Z)) |
		(v & (C6502_N | C6502_V)) | ((v & c->a) ? 0 : C6502_Z); break;
	case 0xe6: a = ZP; goto inc;
	case 0xee: a = ABS;
	inc: ++c->mem[a]; nz(c, c->mem[a]); break;
	case 0xfe: a = (uint16_t)(word(c) + c->x); goto inc;
	case 0xc6: a = ZP; goto dec;
	case 0xce: a = ABS;
	dec: --c->mem[a]; nz(c, c->mem[a]); break;
	case 0xde: a = (uint16_t)(word(c) + c->x); goto dec;
	case 0xe8: ++c->x; nz(c, c->x); break;
	case 0xc8: ++c->y; nz(c, c->y); break;
	case 0xca: --c->x; nz(c, c->x); break;
	case 0x88: --c->y; nz(c, c->y); break;
	case 0x66: a = ZP; goto ror;
	case 0x6e: a = ABS;
	ror: v = c->mem[a]; c->mem[a] = (v >> 1) | ((c->p & C6502_C) << 7);
		c->p = (c->p & ~C6502_C) | (v & 1); nz(c, c->mem[a]); break;
	case 0x0a: v = c->a; c->a <<= 1;
		c->p = (c->p & ~C6502_C) | (v >> 7); nz(c, c->a); break;
	case 0x4a: c->p = (c->p & ~C6502_C) | (c->a & 1);
		c->a >>= 1; nz(c, c->a); break;
	case 0xaa: LOAD(x, c->a); break;
	case 0xa8: LOAD(y, c->a); break;
	case 0x8a: LOAD(a, c->x); break;
	case 0x98: LOAD(a, c->y); break;
	case 0x48: push(c, c->a); break;
	case 0x08: push(c, c->p | C6502_B | C6502_U); break;
	case 0x68: LOAD(a, pop(c)); break;
	case 0x28: c->p = pop(c) | C6502_U; break;
	case 0x18: c->p &= ~C6502_C; break;
	case 0x38: c->p |= C6502_C; break;
	case 0x78: c->p |= C6502_I; break;
	case 0x90: BRANCH(!(c->p & C6502_C)); break;
	case 0xb0: BRANCH(c->p & C6502_C); break;
	case 0xf0: BRANCH(c->p & C6502_Z); break;
	case 0xd0: BRANCH(!(c->p & C6502_Z)); break;
	case 0x10: BRANCH(!(c->p & C6502_N)); break;
	case 0x30: BRANCH(c->p & C6502_N); break;
	case 0x4c: c->pc = ABS; break;
	case 0x20: a = ABS; v = (c->pc - 1) >> 8; push(c, v);
		push(c, c->pc - 1); c->pc = a; break;
	case 0x60: sim6502_rts(c); break;
	default: return op + 1;
	}
#undef LOAD
#undef BRANCH
#undef ZP
#undef ABS
#undef INDY
	return 0;
}
