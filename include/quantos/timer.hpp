#pragma once

#include <stdint.h>

namespace quantos::timer {
void initialize(uint32_t frequency_hz);
uint32_t ticks();
uint32_t frequency();
uint32_t uptime_seconds();
void on_tick();
}
