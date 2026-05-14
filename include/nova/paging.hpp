#pragma once

#include <stdint.h>

namespace nova::paging {
void initialize(uint32_t memory_kib);
bool is_enabled();
uint32_t mapped_mebibytes();
}

