#pragma once

#include <stdint.h>

namespace nova::pic {
void remap();
void set_mask(uint8_t irq);
void clear_mask(uint8_t irq);
void send_eoi(uint8_t irq);
}

