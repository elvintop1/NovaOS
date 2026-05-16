#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::serial {
bool initialize();
bool is_ready();
void write(char character);
void write(const char* text);
void write(std::string_view text);
void write_hex(uint32_t value);
}

