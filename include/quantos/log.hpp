#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::log {
enum class Level : uint8_t {
	Debug,
	Info,
	Warn,
	Error,
};

void initialize();
void write(Level level, std::string_view message);
void debug(std::string_view message);
void info(std::string_view message);
void warn(std::string_view message);
void error(std::string_view message);
void clear();
uint32_t copy_to(uint8_t* output, uint32_t capacity);
uint32_t entry_count();
uint32_t dropped_bytes();
std::string_view level_name(Level level);
}
