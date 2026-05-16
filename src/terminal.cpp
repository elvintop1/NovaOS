#include "quantos/terminal.hpp"

namespace quantos::terminal {
namespace {
constexpr size_t kVgaWidth = 80;
constexpr size_t kVgaHeight = 25;
volatile uint16_t* const kVgaBuffer = reinterpret_cast<uint16_t*>(0xB8000);

size_t row = 0;
size_t column = 0;
uint8_t color = 0;

uint8_t make_color(Color foreground, Color background)
{
	return static_cast<uint8_t>(foreground) | (static_cast<uint8_t>(background) << 4);
}

uint16_t make_entry(char character)
{
	return static_cast<uint16_t>(character) | (static_cast<uint16_t>(color) << 8);
}

void put_at(char character, size_t x, size_t y)
{
	kVgaBuffer[y * kVgaWidth + x] = make_entry(character);
}

void scroll()
{
	for (size_t y = 1; y < kVgaHeight; ++y) {
		for (size_t x = 0; x < kVgaWidth; ++x) {
			kVgaBuffer[(y - 1) * kVgaWidth + x] = kVgaBuffer[y * kVgaWidth + x];
		}
	}

	for (size_t x = 0; x < kVgaWidth; ++x) {
		put_at(' ', x, kVgaHeight - 1);
	}
}

void newline()
{
	column = 0;
	if (++row == kVgaHeight) {
		scroll();
		row = kVgaHeight - 1;
	}
}
}

void initialize()
{
	row = 0;
	column = 0;
	set_color(Color::LightGreen, Color::Black);
	clear();
}

void set_color(Color foreground, Color background)
{
	color = make_color(foreground, background);
}

void clear()
{
	for (size_t y = 0; y < kVgaHeight; ++y) {
		for (size_t x = 0; x < kVgaWidth; ++x) {
			put_at(' ', x, y);
		}
	}

	row = 0;
	column = 0;
}

void put(char character)
{
	if (character == '\n') {
		newline();
		return;
	}

	if (character == '\b') {
		if (column > 0) {
			--column;
			put_at(' ', column, row);
		}
		return;
	}

	put_at(character, column, row);
	if (++column == kVgaWidth) {
		newline();
	}
}

void write(const char* text)
{
	for (size_t i = 0; text[i] != '\0'; ++i) {
		put(text[i]);
	}
}

void write(std::string_view text)
{
	for (char character : text) {
		put(character);
	}
}

void write_line(const char* text)
{
	write(text);
	put('\n');
}

void write_line(std::string_view text)
{
	write(text);
	put('\n');
}

void write_uint(uint32_t value)
{
	char buffer[11];
	size_t index = 0;

	if (value == 0) {
		put('0');
		return;
	}

	while (value > 0 && index < sizeof(buffer)) {
		buffer[index++] = static_cast<char>('0' + (value % 10));
		value /= 10;
	}

	while (index > 0) {
		put(buffer[--index]);
	}
}

void write_hex(uint32_t value)
{
	const char* digits = "0123456789ABCDEF";
	write("0x");

	for (int shift = 28; shift >= 0; shift -= 4) {
		put(digits[(value >> shift) & 0xF]);
	}
}
}
