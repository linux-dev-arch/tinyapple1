
#include <stdint.h>
#include <stdio.h>
#include "apple1.h"

#ifdef WINDOWS
#include <windows.h>
#endif

#ifndef WINDOWS
#include <fcntl.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
static struct termios orig_termios;
static int orig_flags;

static void restore_terminal(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
    fcntl(STDIN_FILENO, F_SETFL, orig_flags);
}

void init_console(void) {
    /* 1. Save original terminal and file descriptor flags */
    tcgetattr(STDIN_FILENO, &orig_termios);
    orig_flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    atexit(restore_terminal);

    /* 2. Disable canonical mode (no Enter needed) and ECHO */
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    /* 3. Make STDIN_FILENO non-blocking (returns -1 immediately if no key) */
    fcntl(STDIN_FILENO, F_SETFL, orig_flags | O_NONBLOCK);
}
#endif
static uint8_t keyboard_control;
static uint8_t display_control;

static uint8_t keyboard_ddr;
static uint8_t display_ddr;

static uint8_t keyboard_data;
static int keyboard_ready;

uint8_t apple1_read(uint8_t *mem, uint16_t addr)
{
    switch (addr) {
    case 0xD010:
        if (!(keyboard_control & 0x04))
            return keyboard_ddr;

        if (keyboard_ready) {
            keyboard_ready = 0;
            return keyboard_data;
        }

        return 0;

    case 0xD011:

#ifdef WINDOWS
        HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
        INPUT_RECORD ir;
        DWORD count = 0;

        while (PeekConsoleInputW(hIn, &ir, 1, &count) && count > 0) {
            ReadConsoleInputW(hIn, &ir, 1, &count);

            if (ir.EventType == KEY_EVENT && ir.Event.KeyEvent.bKeyDown) {
                WCHAR wch = ir.Event.KeyEvent.uChar.UnicodeChar;
                if (wch > 0 && wch < 128) {
                    uint8_t ch = (uint8_t)wch;

                    /* Allow Ctrl+C to exit the emulator */
                    if (ch == 0x03) exit(0);

                    if (ch == 0x08) ch = '_';
                    if (ch >= 'a' && ch <= 'z') ch -= ('a' - 'A');

                    keyboard_data = ch | 0x80;
                    keyboard_ready = 1;
                    break;
                }
            }
        }
#endif


#ifndef WINDOWS

uint8_t ch;
    if (read(STDIN_FILENO, &ch, 1) == 1) {
        /* Linux Enter ('\n') -> Apple I CR ('\r') */
        if (ch == '\n') ch = '\r';

        /* Linux Backspace/DEL (0x7F or 0x08) -> Apple I Rubout ('_') */
        if (ch == 0x7F || ch == 0x08) ch = '_';

        /* Convert lowercase to uppercase */
        if (ch >= 'a' && ch <= 'z') ch -= ('a' - 'A');

        /* Apple I keyboard sets bit 7 */
        keyboard_data = ch | 0x80;
        keyboard_ready = 1;
    }

#endif
        //return keyboard_control;
	return (keyboard_control & 0x3F) |
               (keyboard_ready ? 0x80 : 0);
    case 0xD012:
    	if (!(display_control & 0x04))
    	    return display_ddr;

	    return 0x00;

    case 0xD013:
        return display_control;

    default:
        return mem[addr];
    }
}

void apple1_write(uint8_t *mem, uint16_t addr, uint8_t value)
{
    switch (addr) {
    case 0xD010:
        if (!(keyboard_control & 0x04))
            keyboard_ddr = value;
        break;

    case 0xD011:
        keyboard_control = value & 0x3F;
        break;

    case 0xD012:
    if (display_control & 0x04) {
        value &= 0x7F;

        if (value == '\r')
            putchar('\n');
        if (value == '_')
            printf("\b \b");
	else
            putchar(value);

        fflush(stdout);
    } else {
        display_ddr = value;
    }
    break;
    case 0xD013:
        display_control = value & 0x3F;
        break;

    default:
        mem[addr] = value;
        break;
    }
}

