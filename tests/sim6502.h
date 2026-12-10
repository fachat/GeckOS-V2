#ifndef SIM6502_H
#define SIM6502_H

#include <stdint.h>

enum { C6502_C = 1, C6502_Z = 2, C6502_I = 4, C6502_D = 8,
       C6502_B = 16, C6502_U = 32, C6502_V = 64, C6502_N = 128 };

typedef struct {
	uint8_t mem[65536];
	uint16_t pc;
	uint8_t a, x, y, sp, p;
	unsigned long steps;
} Sim6502;

/* Returns 0 on success, or the unsupported opcode plus one on failure. */
int sim6502_step(Sim6502 *cpu);
void sim6502_rts(Sim6502 *cpu);

#endif
