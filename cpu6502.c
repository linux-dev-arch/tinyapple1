
#include "cpu6502.h"
#include "apple1.h"
#define F_C 0x01
#define F_Z 0x02
#define F_I 0x04
#define F_D 0x08
#define F_B 0x10
#define F_U 0x20
#define F_V 0x40
#define F_N 0x80

//#define RD(a)       (c->mem[(uint16_t)(a)])
//#define WR(a,v)     (c->mem[(uint16_t)(a)] = (uint8_t)(v))

#define RD(a) apple1_read(c->mem, (uint16_t)(a))
#define WR(a,v) apple1_write(c->mem, (uint16_t)(a), (uint8_t)(v))
/*

static uint8_t fetch8(cpu6502_t *c)
{
    return c->mem[c->pc++];
}
*/
static uint8_t fetch8(cpu6502_t *c)
{
    return RD(c->pc++);
}


static uint16_t fetch16(cpu6502_t *c)
{
    uint16_t lo = fetch8(c);
    return lo | ((uint16_t)fetch8(c) << 8);
}

static uint16_t read16(cpu6502_t *c, uint16_t a)
{
    return RD(a) | ((uint16_t)RD(a + 1) << 8);
}

/* 6502 JMP indirect page-boundary bug */
static uint16_t read16_bug(cpu6502_t *c, uint16_t a)
{
    uint16_t hi_addr = (a & 0xFF00) | ((a + 1) & 0x00FF);
    return RD(a) | ((uint16_t)RD(hi_addr) << 8);
}

static void push(cpu6502_t *c, uint8_t v)
{
    WR(0x0100 | c->sp, v);
    c->sp--;
}

static uint8_t pop(cpu6502_t *c)
{
    c->sp++;
    return RD(0x0100 | c->sp);
}

static void set_nz(cpu6502_t *c, uint8_t v)
{
    c->p = (c->p & ~(F_N | F_Z)) |
           (v == 0 ? F_Z : 0) |
           (v & F_N) | F_U;
}

static void set_flag(cpu6502_t *c, uint8_t f, int v)
{
    if (v) c->p |= f;
    else c->p &= ~f;
    c->p |= F_U;
}

static void adc(cpu6502_t *c, uint8_t v)
{
    uint8_t a = c->a;
    uint16_t sum = (uint16_t)a + v + !!(c->p & F_C);
    uint8_t binary = (uint8_t)sum;

    set_flag(c, F_V, (~(a ^ v) & (a ^ binary) & 0x80) != 0);

    if (c->p & F_D) {
        uint16_t lo = (a & 0x0F) + (v & 0x0F) + !!(c->p & F_C);
        uint16_t hi = (a >> 4) + (v >> 4);

        if (lo > 9) {
            lo += 6;
            hi++;
        }

        if (hi > 9)
            hi += 6;

        set_flag(c, F_C, hi > 15);
        c->a = (uint8_t)((hi << 4) | (lo & 0x0F));
        set_nz(c, binary);
    } else {
        set_flag(c, F_C, sum > 255);
        c->a = binary;
        set_nz(c, c->a);
    }
}

static void sbc(cpu6502_t *c, uint8_t v)
{
    uint8_t a = c->a;
    int borrow = !(c->p & F_C);
    int diff = (int)a - v - borrow;
    uint8_t binary = (uint8_t)diff;

    set_flag(c, F_V, ((a ^ binary) & (a ^ v) & 0x80) != 0);
    set_flag(c, F_C, diff >= 0);

    if (c->p & F_D) {
        int lo = (a & 15) - (v & 15) - borrow;
        int hi = (a >> 4) - (v >> 4);

        if (lo < 0) {
            lo -= 6;
            hi--;
        }

        if (hi < 0)
            hi -= 6;

        c->a = (uint8_t)(((hi << 4) & 0xF0) | (lo & 15));
        set_nz(c, binary);
    } else {
        c->a = binary;
        set_nz(c, c->a);
    }
}

/* Addressing modes. page_cross is set when applicable. */

static int page_cross;

static uint16_t zp(cpu6502_t *c)
{
    return fetch8(c);
}

static uint16_t zpx(cpu6502_t *c)
{
    return (uint8_t)(fetch8(c) + c->x);
}

static uint16_t zpy(cpu6502_t *c)
{
    return (uint8_t)(fetch8(c) + c->y);
}

static uint16_t abs_addr(cpu6502_t *c)
{
    return fetch16(c);
}

static uint16_t absx(cpu6502_t *c)
{
    uint16_t base = fetch16(c);
    uint16_t addr = base + c->x;
    page_cross = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

static uint16_t absy(cpu6502_t *c)
{
    uint16_t base = fetch16(c);
    uint16_t addr = base + c->y;
    page_cross = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

static uint16_t indx(cpu6502_t *c)
{
    uint8_t z = (uint8_t)(fetch8(c) + c->x);
    return RD(z) | ((uint16_t)RD((uint8_t)(z + 1)) << 8);
}

static uint16_t indy(cpu6502_t *c)
{
    uint8_t z = fetch8(c);
    uint16_t base = RD(z) | ((uint16_t)RD((uint8_t)(z + 1)) << 8);
    uint16_t addr = base + c->y;
    page_cross = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

static void compare(cpu6502_t *c, uint8_t a, uint8_t b)
{
    uint8_t r = a - b;
    set_flag(c, F_C, a >= b);
    set_nz(c, r);
}

static void branch(cpu6502_t *c, int condition, int *cycles)
{
    int8_t offset = (int8_t)fetch8(c);

    if (condition) {
        uint16_t old = c->pc;
        c->pc += offset;
        (*cycles)++;
        if ((old & 0xFF00) != (c->pc & 0xFF00))
            (*cycles)++;
    }
}

void cpu6502_reset(cpu6502_t *c)
{
    c->a = c->x = c->y = 0;
    c->sp = 0xFD;
    c->p = F_I | F_U;
    c->pc = read16(c, 0xFFFC);
    c->cycles = 7;
    c->stopped = 0;
}

void cpu6502_irq(cpu6502_t *c)
{
    if (c->p & F_I)
        return;

    push(c, c->pc >> 8);
    push(c, c->pc);
    push(c, (c->p & ~F_B) | F_U);
    c->p |= F_I;
    c->pc = read16(c, 0xFFFE);
    c->cycles += 7;
}

void cpu6502_nmi(cpu6502_t *c)
{
    push(c, c->pc >> 8);
    push(c, c->pc);
    push(c, (c->p & ~F_B) | F_U);
    c->p |= F_I;
    c->pc = read16(c, 0xFFFA);
    c->cycles += 7;
}

int cpu6502_step(cpu6502_t *c)
{
    uint8_t op, v;
    uint16_t a;
    int cycles = 2;

    if (c->stopped)
        return 0;

    page_cross = 0;
    op = fetch8(c);

#define IMM() fetch8(c)
#define READ(addr) RD(addr)
#define WRITE(addr,val) WR(addr,val)

#define LDA(addr,cy) do { c->a=READ(addr); set_nz(c,c->a); cycles=(cy); } while(0)
#define LDX(addr,cy) do { c->x=READ(addr); set_nz(c,c->x); cycles=(cy); } while(0)
#define LDY(addr,cy) do { c->y=READ(addr); set_nz(c,c->y); cycles=(cy); } while(0)

#define ORA(val) do { c->a |= (val); set_nz(c,c->a); } while(0)
#define AND(val) do { c->a &= (val); set_nz(c,c->a); } while(0)
#define EOR(val) do { c->a ^= (val); set_nz(c,c->a); } while(0)

#define ASL(v) do { set_flag(c,F_C,(v)&0x80); (v)<<=1; set_nz(c,v); } while(0)
#define LSR(v) do { set_flag(c,F_C,(v)&1); (v)>>=1; set_nz(c,v); } while(0)
#define ROL(v) do { uint8_t oldc=!!(c->p&F_C); set_flag(c,F_C,(v)&0x80); (v)=((v)<<1)|oldc; set_nz(c,v); } while(0)
#define ROR(v) do { uint8_t oldc=!!(c->p&F_C); set_flag(c,F_C,(v)&1); (v)=((v)>>1)|(oldc<<7); set_nz(c,v); } while(0)

#define INC(addr) do { v=READ(addr)+1; WRITE(addr,v); set_nz(c,v); } while(0)
#define DEC(addr) do { v=READ(addr)-1; WRITE(addr,v); set_nz(c,v); } while(0)

    switch (op) {
    /* ORA */
    case 0x09: ORA(IMM()); break;
    case 0x05: ORA(READ(zp(c))); cycles=3; break;
    case 0x15: ORA(READ(zpx(c))); cycles=4; break;
    case 0x0D: ORA(READ(abs_addr(c))); cycles=4; break;
    case 0x1D: a=absx(c); ORA(READ(a)); cycles=4+page_cross; break;
    case 0x19: a=absy(c); ORA(READ(a)); cycles=4+page_cross; break;
    case 0x01: ORA(READ(indx(c))); cycles=6; break;
    case 0x11: a=indy(c); ORA(READ(a)); cycles=5+page_cross; break;

    /* AND */
    case 0x29: AND(IMM()); break;
    case 0x25: AND(READ(zp(c))); cycles=3; break;
    case 0x35: AND(READ(zpx(c))); cycles=4; break;
    case 0x2D: AND(READ(abs_addr(c))); cycles=4; break;
    case 0x3D: a=absx(c); AND(READ(a)); cycles=4+page_cross; break;
    case 0x39: a=absy(c); AND(READ(a)); cycles=4+page_cross; break;
    case 0x21: AND(READ(indx(c))); cycles=6; break;
    case 0x31: a=indy(c); AND(READ(a)); cycles=5+page_cross; break;

    /* EOR */
    case 0x49: EOR(IMM()); break;
    case 0x45: EOR(READ(zp(c))); cycles=3; break;
    case 0x55: EOR(READ(zpx(c))); cycles=4; break;
    case 0x4D: EOR(READ(abs_addr(c))); cycles=4; break;
    case 0x5D: a=absx(c); EOR(READ(a)); cycles=4+page_cross; break;
    case 0x59: a=absy(c); EOR(READ(a)); cycles=4+page_cross; break;
    case 0x41: EOR(READ(indx(c))); cycles=6; break;
    case 0x51: a=indy(c); EOR(READ(a)); cycles=5+page_cross; break;

    /* ADC */
    case 0x69: adc(c,IMM()); break;
    case 0x65: adc(c,READ(zp(c))); cycles=3; break;
    case 0x75: adc(c,READ(zpx(c))); cycles=4; break;
    case 0x6D: adc(c,READ(abs_addr(c))); cycles=4; break;
    case 0x7D: a=absx(c); adc(c,READ(a)); cycles=4+page_cross; break;
    case 0x79: a=absy(c); adc(c,READ(a)); cycles=4+page_cross; break;
    case 0x61: adc(c,READ(indx(c))); cycles=6; break;
    case 0x71: a=indy(c); adc(c,READ(a)); cycles=5+page_cross; break;

    /* SBC */
    case 0xE9: case 0xEB: sbc(c,IMM()); break;
    case 0xE5: sbc(c,READ(zp(c))); cycles=3; break;
    case 0xF5: sbc(c,READ(zpx(c))); cycles=4; break;
    case 0xED: sbc(c,READ(abs_addr(c))); cycles=4; break;
    case 0xFD: a=absx(c); sbc(c,READ(a)); cycles=4+page_cross; break;
    case 0xF9: a=absy(c); sbc(c,READ(a)); cycles=4+page_cross; break;
    case 0xE1: sbc(c,READ(indx(c))); cycles=6; break;
    case 0xF1: a=indy(c); sbc(c,READ(a)); cycles=5+page_cross; break;

    /* LDA */
    case 0xA9: c->a=IMM(); set_nz(c,c->a); break;
    case 0xA5: LDA(zp(c),3); break;
    case 0xB5: LDA(zpx(c),4); break;
    case 0xAD: LDA(abs_addr(c),4); break;
    case 0xBD: a=absx(c); LDA(a,4+page_cross); break;
    case 0xB9: a=absy(c); LDA(a,4+page_cross); break;
    case 0xA1: LDA(indx(c),6); break;
    case 0xB1: a=indy(c); LDA(a,5+page_cross); break;

    /* LDX */
    case 0xA2: c->x=IMM(); set_nz(c,c->x); break;
    case 0xA6: LDX(zp(c),3); break;
    case 0xB6: LDX(zpy(c),4); break;
    case 0xAE: LDX(abs_addr(c),4); break;
    case 0xBE: a=absy(c); LDX(a,4+page_cross); break;

    /* LDY */
    case 0xA0: c->y=IMM(); set_nz(c,c->y); break;
    case 0xA4: LDY(zp(c),3); break;
    case 0xB4: LDY(zpx(c),4); break;
    case 0xAC: LDY(abs_addr(c),4); break;
    case 0xBC: a=absx(c); LDY(a,4+page_cross); break;

    /* STA */
    case 0x85: WRITE(zp(c),c->a); cycles=3; break;
    case 0x95: WRITE(zpx(c),c->a); cycles=4; break;
    case 0x8D: WRITE(abs_addr(c),c->a); cycles=4; break;
    case 0x9D: WRITE(absx(c),c->a); cycles=5; break;
    case 0x99: WRITE(absy(c),c->a); cycles=5; break;
    case 0x81: WRITE(indx(c),c->a); cycles=6; break;
    case 0x91: WRITE(indy(c),c->a); cycles=6; break;

    /* STX */
    case 0x86: WRITE(zp(c),c->x); cycles=3; break;
    case 0x96: WRITE(zpy(c),c->x); cycles=4; break;
    case 0x8E: WRITE(abs_addr(c),c->x); cycles=4; break;

    /* STY */
    case 0x84: WRITE(zp(c),c->y); cycles=3; break;
    case 0x94: WRITE(zpx(c),c->y); cycles=4; break;
    case 0x8C: WRITE(abs_addr(c),c->y); cycles=4; break;

    /* CMP */
    case 0xC9: compare(c,c->a,IMM()); break;
    case 0xC5: compare(c,c->a,READ(zp(c))); cycles=3; break;
    case 0xD5: compare(c,c->a,READ(zpx(c))); cycles=4; break;
    case 0xCD: compare(c,c->a,READ(abs_addr(c))); cycles=4; break;
    case 0xDD: a=absx(c); compare(c,c->a,READ(a)); cycles=4+page_cross; break;
    case 0xD9: a=absy(c); compare(c,c->a,READ(a)); cycles=4+page_cross; break;
    case 0xC1: compare(c,c->a,READ(indx(c))); cycles=6; break;
    case 0xD1: a=indy(c); compare(c,c->a,READ(a)); cycles=5+page_cross; break;

    /* CPX / CPY */
    case 0xE0: compare(c,c->x,IMM()); break;
    case 0xE4: compare(c,c->x,READ(zp(c))); cycles=3; break;
    case 0xEC: compare(c,c->x,READ(abs_addr(c))); cycles=4; break;
    case 0xC0: compare(c,c->y,IMM()); break;
    case 0xC4: compare(c,c->y,READ(zp(c))); cycles=3; break;
    case 0xCC: compare(c,c->y,READ(abs_addr(c))); cycles=4; break;

    /* INC / DEC */
    case 0xE6: a=zp(c); INC(a); cycles=5; break;
    case 0xF6: a=zpx(c); INC(a); cycles=6; break;
    case 0xEE: a=abs_addr(c); INC(a); cycles=6; break;
    case 0xFE: a=absx(c); INC(a); cycles=7; break;
    case 0xC6: a=zp(c); DEC(a); cycles=5; break;
    case 0xD6: a=zpx(c); DEC(a); cycles=6; break;
    case 0xCE: a=abs_addr(c); DEC(a); cycles=6; break;
    case 0xDE: a=absx(c); DEC(a); cycles=7; break;

    /* Register increments/decrements */
    case 0xE8: c->x++; set_nz(c,c->x); break;
    case 0xC8: c->y++; set_nz(c,c->y); break;
    case 0xCA: c->x--; set_nz(c,c->x); break;
    case 0x88: c->y--; set_nz(c,c->y); break;

    /* Transfers */
    case 0xAA: c->x=c->a; set_nz(c,c->x); break;
    case 0xA8: c->y=c->a; set_nz(c,c->y); break;
    case 0x8A: c->a=c->x; set_nz(c,c->a); break;
    case 0x98: c->a=c->y; set_nz(c,c->a); break;
    case 0xBA: c->x=c->sp; set_nz(c,c->x); break;
    case 0x9A: c->sp=c->x; break;

    /* Shifts and rotates, accumulator */
    case 0x0A: ASL(c->a); break;
    case 0x4A: LSR(c->a); break;
    case 0x2A: ROL(c->a); break;
    case 0x6A: ROR(c->a); break;

    /* Shifts and rotates, memory */
    case 0x06: a=zp(c); v=READ(a); ASL(v); WRITE(a,v); cycles=5; break;
    case 0x16: a=zpx(c); v=READ(a); ASL(v); WRITE(a,v); cycles=6; break;
    case 0x0E: a=abs_addr(c); v=READ(a); ASL(v); WRITE(a,v); cycles=6; break;
    case 0x1E: a=absx(c); v=READ(a); ASL(v); WRITE(a,v); cycles=7; break;

    case 0x46: a=zp(c); v=READ(a); LSR(v); WRITE(a,v); cycles=5; break;
    case 0x56: a=zpx(c); v=READ(a); LSR(v); WRITE(a,v); cycles=6; break;
    case 0x4E: a=abs_addr(c); v=READ(a); LSR(v); WRITE(a,v); cycles=6; break;
    case 0x5E: a=absx(c); v=READ(a); LSR(v); WRITE(a,v); cycles=7; break;

    case 0x26: a=zp(c); v=READ(a); ROL(v); WRITE(a,v); cycles=5; break;
    case 0x36: a=zpx(c); v=READ(a); ROL(v); WRITE(a,v); cycles=6; break;
    case 0x2E: a=abs_addr(c); v=READ(a); ROL(v); WRITE(a,v); cycles=6; break;
    case 0x3E: a=absx(c); v=READ(a); ROL(v); WRITE(a,v); cycles=7; break;

    case 0x66: a=zp(c); v=READ(a); ROR(v); WRITE(a,v); cycles=5; break;
    case 0x76: a=zpx(c); v=READ(a); ROR(v); WRITE(a,v); cycles=6; break;
    case 0x6E: a=abs_addr(c); v=READ(a); ROR(v); WRITE(a,v); cycles=6; break;
    case 0x7E: a=absx(c); v=READ(a); ROR(v); WRITE(a,v); cycles=7; break;

    /* BIT */
    case 0x24:
        v=READ(zp(c));
        set_flag(c,F_Z,!(c->a&v));
        c->p=(c->p&~(F_N|F_V))|(v&(F_N|F_V))|F_U;
        cycles=3; break;
    case 0x2C:
        v=READ(abs_addr(c));
        set_flag(c,F_Z,!(c->a&v));
        c->p=(c->p&~(F_N|F_V))|(v&(F_N|F_V))|F_U;
        cycles=4; break;

    /* Branches */
    case 0x10: branch(c,!(c->p&F_N),&cycles); break;
    case 0x30: branch(c,!!(c->p&F_N),&cycles); break;
    case 0x50: branch(c,!(c->p&F_V),&cycles); break;
    case 0x70: branch(c,!!(c->p&F_V),&cycles); break;
    case 0x90: branch(c,!(c->p&F_C),&cycles); break;
    case 0xB0: branch(c,!!(c->p&F_C),&cycles); break;
    case 0xD0: branch(c,!(c->p&F_Z),&cycles); break;
    case 0xF0: branch(c,!!(c->p&F_Z),&cycles); break;

    /* JMP */
    case 0x4C: c->pc=fetch16(c); cycles=3; break;
    case 0x6C: c->pc=read16_bug(c,fetch16(c)); cycles=5; break;

    /* JSR / RTS */
    case 0x20: {
        uint16_t target = fetch16(c);
        /* Push address of the last byte of the JSR instruction. */
        uint16_t return_addr = c->pc - 1;

        push(c, return_addr >> 8);
        push(c, return_addr & 0xFF);

        c->pc = target;
        cycles = 6;
        break;
}

    case 0x60:
        a=pop(c);
        a|=(uint16_t)pop(c)<<8;
        c->pc=a+1;
        cycles=6; break;

    /* BRK / RTI */
    case 0x00:
        c->pc++;
        push(c,c->pc>>8);
        push(c,c->pc);
        push(c,c->p|F_B|F_U);
        c->p|=F_I;
        c->pc=read16(c,0xFFFE);
        cycles=7; break;

    case 0x40:
        c->p=(pop(c)&~F_B)|F_U;
        c->pc=pop(c);
        c->pc|=(uint16_t)pop(c)<<8;
        cycles=6; break;

    /* Stack */
    case 0x48: push(c,c->a); cycles=3; break;
    case 0x68: c->a=pop(c); set_nz(c,c->a); cycles=4; break;
    case 0x08: push(c,c->p|F_B|F_U); cycles=3; break;
    case 0x28: c->p=(pop(c)&~F_B)|F_U; cycles=4; break;

    /* Flags */
    case 0x18: c->p&=~F_C; break;
    case 0x38: c->p|=F_C; break;
    case 0x58: c->p&=~F_I; break;
    case 0x78: c->p|=F_I; break;
    case 0xB8: c->p&=~F_V; break;
    case 0xD8: c->p&=~F_D; break;
    case 0xF8: c->p|=F_D; break;

    case 0xEA: break; /* NOP */

    default:
        c->stopped = 1;
        cycles = 0;
        break;
    }

    c->p |= F_U;
    c->cycles += cycles;

#undef IMM
#undef READ
#undef WRITE
#undef LDA
#undef LDX
#undef LDY
#undef ORA
#undef AND
#undef EOR
#undef ASL
#undef LSR
#undef ROL
#undef ROR
#undef INC
#undef DEC

    return cycles;
}

void cpu6502_run(cpu6502_t *c, uint32_t cycle_budget)
{
    uint32_t start = c->cycles;

    while (!c->stopped &&
           (uint32_t)(c->cycles - start) < cycle_budget) {
        cpu6502_step(c);
    }
}
