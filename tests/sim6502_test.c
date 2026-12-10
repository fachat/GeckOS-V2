#include "sim6502.h"

#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
	fprintf(stderr, "sim6502:%d: %s\n", __LINE__, #x); return 1; \
} } while (0)

int main(void)
{
	Sim6502 c;
	/* ADC overflow, stack, JSR/RTS, indexed zero-page wrapping and branch. */
	static const unsigned char code[] = {
		0xa9, 0x7f,       /* lda #$7f */
		0x18,             /* clc */
		0x69, 0x01,       /* adc #1 */
		0x48,             /* pha */
		0x20, 0x17, 0x02, /* jsr $0217 */
		0x68,             /* pla */
		0xa2, 0x02,       /* ldx #2 */
		0xb5, 0xff,       /* lda $ff,x */
		0xc9, 0x42,       /* cmp #$42 */
		0xd0, 0x02,       /* bne $0214 */
		0xa0, 0x33,       /* ldy #$33 */
		0x4c, 0x1a, 0x02, /* jmp $021a */
		0xa9, 0xff, 0x60  /* lda #$ff; rts */
	};
	unsigned i;
	memset(&c, 0, sizeof c);
	memcpy(c.mem + 0x200, code, sizeof code);
	c.pc = 0x200; c.sp = 0xff; c.p = C6502_U;
	c.mem[1] = 0x42;
	for (i = 0; i < 3; i++) CHECK(!sim6502_step(&c));
	CHECK(c.a == 0x80 && (c.p & C6502_V) && (c.p & C6502_N));
	while (c.pc != 0x21a && c.steps < 40) CHECK(!sim6502_step(&c));
	CHECK(c.pc == 0x21a && c.a == 0x42 && c.y == 0x33 && c.sp == 0xff);

	/* Indirect-indexed pointer and effective address both wrap. */
	memset(&c, 0, sizeof c);
	c.pc = 0x200; c.p = C6502_U; c.y = 2;
	c.mem[0x200] = 0xb1; c.mem[0x201] = 0xff;
	c.mem[0xff] = 0xff; c.mem[0] = 0xff; c.mem[1] = 0x81;
	CHECK(!sim6502_step(&c));
	CHECK(c.a == 0x81 && (c.p & C6502_N));

	/* Indexed operations wrap addresses and update flags as appropriate. */
	{
		static const unsigned char indexed[] = {
			0x78, 0x4a, 0x9d, 0xff, 0xff, 0xbc, 0xff, 0xff,
			0xfe, 0xff, 0xff, 0xde, 0xff, 0xff, 0x1d, 0xff, 0xff,
			0x49, 0xff, 0xdd, 0xff, 0xff, 0x38, 0xfd, 0xff, 0xff,
			0x3d, 0xff, 0xff
		};
		memset(&c, 0, sizeof c);
		memcpy(c.mem + 0x200, indexed, sizeof indexed);
		c.pc = 0x200; c.p = C6502_U; c.x = 2; c.a = 3;
		CHECK(!sim6502_step(&c) && (c.p & C6502_I));
		CHECK(!sim6502_step(&c) && c.a == 1 && (c.p & C6502_C));
		CHECK(!sim6502_step(&c) && c.mem[1] == 1);
		CHECK(!sim6502_step(&c) && c.y == 1);
		CHECK(!sim6502_step(&c) && c.mem[1] == 2);
		CHECK(!sim6502_step(&c) && c.mem[1] == 1);
		CHECK(!sim6502_step(&c) && c.a == 1);
		CHECK(!sim6502_step(&c) && c.a == 0xfe && (c.p & C6502_N));
		CHECK(!sim6502_step(&c) && (c.p & C6502_C));
		CHECK(!sim6502_step(&c));
		CHECK(!sim6502_step(&c) && c.a == 0xfd && (c.p & C6502_C));
		CHECK(!sim6502_step(&c) && c.a == 1);
	}

	/* ASL sets carry from bit 7 and updates zero and negative flags. */
	memset(&c, 0, sizeof c);
	c.pc = 0x200; c.p = C6502_U; c.a = 0x80;
	c.mem[0x200] = 0x0a; c.mem[0x201] = 0x0a;
	CHECK(!sim6502_step(&c) && c.a == 0 &&
		(c.p & C6502_C) && (c.p & C6502_Z) && !(c.p & C6502_N));
	c.a = 0x40;
	CHECK(!sim6502_step(&c) && c.a == 0x80 &&
		!(c.p & C6502_C) && !(c.p & C6502_Z) && (c.p & C6502_N));

	/* ORA (zp),y reads through the zeropage pointer plus Y. */
	memset(&c, 0, sizeof c);
	c.pc = 0x200; c.p = C6502_U; c.a = 0x01; c.y = 2;
	c.mem[0x200] = 0x11; c.mem[0x201] = 0x10;
	c.mem[0x10] = 0x00; c.mem[0x11] = 0x03; c.mem[0x302] = 0x80;
	CHECK(!sim6502_step(&c) && c.a == 0x81 && (c.p & C6502_N));

	/* BPL branches on a clear negative flag, including backwards offsets. */
	memset(&c, 0, sizeof c);
	c.pc = 0x200; c.p = C6502_U;
	c.mem[0x200] = 0x10; c.mem[0x201] = 0xfe;
	CHECK(!sim6502_step(&c) && c.pc == 0x200);
	c.p |= C6502_N;
	CHECK(!sim6502_step(&c) && c.pc == 0x202);
	c.mem[c.pc] = 0x02;
	CHECK(sim6502_step(&c) == 3);
	puts("sim6502 self-test passed");
	return 0;
}
