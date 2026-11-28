
#ifndef CPU6502_H
#define CPU6502_H

#include <stdint.h>

typedef struct {
    uint8_t a, x, y;
    uint8_t sp, p;
    uint16_t pc;

    uint8_t mem[65536];

    uint32_t cycles;
    uint8_t stopped;
} cpu6502_t;

void cpu6502_reset(cpu6502_t *c);
int cpu6502_step(cpu6502_t *c);
void cpu6502_run(cpu6502_t *c, uint32_t cycle_budget);

void cpu6502_irq(cpu6502_t *c);
void cpu6502_nmi(cpu6502_t *c);

#endif
