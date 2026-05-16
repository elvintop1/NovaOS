#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string_view>

namespace quantos::terminal {
enum class Color : uint8_t {
	Black = 0,
	Blue = 1,
	Green = 2,
	Cyan = 3,
	Red = 4,
	Magenta = 5,
	Brown = 6,
	LightGrey = 7,
	DarkGrey = 8,
	LightBlue = 9,
	LightGreen = 10,
	LightCyan = 11,
	LightRed = 12,
	LightMagenta = 13,
	Yellow = 14,
	White = 15,
};

void initialize();
void set_color(Color foreground, Color background);
void clear();
void put(char character);
void write(const char* text);
void write(std::string_view text);
void write_line(const char* text);
void write_line(std::string_view text);
void write_uint(uint32_t value);
void write_hex(uint32_t value);
}
