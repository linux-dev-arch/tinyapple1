
#include <stdint.h>
#include <stdio.h>
#include "apple1.h"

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
        if (keyboard_control & 0x04) {
            if (!keyboard_ready) {
                int ch = getchar();

                if (ch != EOF) {
                    /* Linux Enter -> Apple I carriage return */
                    if (ch == '\n')
                        ch = '\r';

                    /* Convert lowercase to uppercase */
                    if (ch >= 'a' && ch <= 'z')
                        ch -= ('a' - 'A');

                    /* Apple I keyboard sets bit 7 */
                    keyboard_data = ((uint8_t)ch) | 0x80;
                    keyboard_ready = 1;
                }
            }

            return (keyboard_control & 0x3F) |
                   (keyboard_ready ? 0x80 : 0);
        }

        return keyboard_control;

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

