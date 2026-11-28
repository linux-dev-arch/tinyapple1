
#ifndef APPLE1_H
#define APPLE1_H

#include <stdint.h>

uint8_t apple1_read(uint8_t *mem, uint16_t addr);
void apple1_write(uint8_t *mem, uint16_t addr, uint8_t value);

#endif

