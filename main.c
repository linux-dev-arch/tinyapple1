
#include <stdio.h>
#include <stdint.h>

#include "cpu6502.h"
#include "wozmon.h"
#include "apple1.h"
#include "basic.h"
/* Include implementation files here only if you are not compiling
   them separately. */
#include "cpu6502.c"
#include "apple1.c"

#define WOZMON_START  0xFF00
#define WOZMON_SIZE   256

cpu6502_t cpu;

#ifdef WINDOWS
#include <windows.h>

void init_console(void) {
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(hIn, &mode);
    /* Disable line buffering, echo, and mouse/window clutter */
    mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT);
    SetConsoleMode(hIn, mode);
}
#endif


int main(void)
{
#ifndef WINDOWS
init_console();
#endif

    int input;

    /* Clear CPU state and memory. */
    for (unsigned int i = 0; i < sizeof(cpu); i++)
        ((uint8_t *)&cpu)[i] = 0;

    /* Load WOZMON ROM into $FF00-$FFFF. */
    for (unsigned int i = 0; i < WOZMON_SIZE; i++)
        cpu.mem[WOZMON_START + i] = wozmon_rom[i];
    for(unsigned int i = 0;i<4096;i++)
	cpu.mem[0xE000+i]=basic_rom[i];
    /* Install the 6502 reset vector. */
    cpu.mem[0xFFFC] = 0x00;
    cpu.mem[0xFFFD] = 0xFF;

    /* Reset CPU. This should load PC = $FF00. */
    cpu6502_reset(&cpu);

    printf("Apple I WOZMON emulator\n");
    printf("Reset PC: $%04X\n\n", cpu.pc);

    /* Interactive single-step execution. */
    for (;;) {
/*        printf("A:%02X X:%02X Y:%02X SP:%02X P:%02X PC:%04X\n",
               cpu.a,
               cpu.x,
               cpu.y,
               cpu.sp,
               cpu.p,
               cpu.pc);
	printf("PC=%04X OPCODE=%02X NEXT=%02X %02X\n",
       cpu.pc,
       cpu.mem[cpu.pc],
       cpu.mem[(uint16_t)(cpu.pc + 1)],
       cpu.mem[(uint16_t)(cpu.pc + 2)]);
*/
        cpu6502_step(&cpu);

        //printf("Continue? (1 = next instruction, 0 = quit): ");

        //if (scanf("%d", &input) != 1 || input == 0)
          //  break;
    }

    return 0;
}

