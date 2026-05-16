#include "quantos/log.hpp"
#include "quantos/serial.hpp"
#include "quantos/timer.hpp"

#include <array>

namespace quantos::log {
namespace {
constexpr uint32_t kBufferSize = 4096;

std::array<char, kBufferSize> ring {};
uint32_t write_index = 0;
uint32_t used_bytes = 0;
uint32_t dropped = 0;
uint32_t entries = 0;

void append_char(char character)
{
	ring[write_index] = character;
	write_index = (write_index + 1) % ring.size();
	if (used_bytes < ring.size()) {
		++used_bytes;
	} else {
		++dropped;
	}
}

void append(std::string_view text)
{
	for (char character : text) {
		append_char(character);
	}
}

void append_uint(uint32_t value)
{
	char digits[10];
	uint32_t length = 0;
	do {
		digits[length++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value != 0 && length < sizeof(digits));

	while (length > 0) {
		append_char(digits[--length]);
	}
}

void serial_uint(uint32_t value)
{
	char digits[10];
	uint32_t length = 0;
	do {
		digits[length++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value != 0 && length < sizeof(digits));

	while (length > 0) {
		serial::write(digits[--length]);
	}
}

void emit_prefix(Level level)
{
	append("[");
	append_uint(timer::ticks());
	append("] ");
	append(level_name(level));
	append(": ");

	if (serial::is_ready()) {
		serial::write("[");
		serial_uint(timer::ticks());
		serial::write("] ");
		serial::write(level_name(level));
		serial::write(": ");
	}
}
}

void initialize()
{
	for (auto& character : ring) {
		character = '\0';
	}
	write_index = 0;
	used_bytes = 0;
	dropped = 0;
	entries = 0;
}

void write(Level level, std::string_view message)
{
	emit_prefix(level);
	append(message);
	append_char('\n');
	++entries;

	if (serial::is_ready()) {
		serial::write(message);
		serial::write("\n");
	}
}

void debug(std::string_view message)
{
	write(Level::Debug, message);
}

void info(std::string_view message)
{
	write(Level::Info, message);
}

void warn(std::string_view message)
{
	write(Level::Warn, message);
}

void error(std::string_view message)
{
	write(Level::Error, message);
}

void clear()
{
	initialize();
	info("kernel log cleared");
}

uint32_t copy_to(uint8_t* output, uint32_t capacity)
{
	if (output == nullptr || capacity == 0) {
		return 0;
	}

	const uint32_t count = used_bytes < capacity ? used_bytes : capacity;
	const uint32_t start = (write_index + ring.size() - count) % ring.size();
	for (uint32_t i = 0; i < count; ++i) {
		output[i] = static_cast<uint8_t>(ring[(start + i) % ring.size()]);
	}
	return count;
}

uint32_t entry_count()
{
	return entries;
}

uint32_t dropped_bytes()
{
	return dropped;
}

std::string_view level_name(Level level)
{
	switch (level) {
	case Level::Debug:
		return "debug";
	case Level::Info:
		return "info";
	case Level::Warn:
		return "warn";
	case Level::Error:
		return "error";
	}
	return "unknown";
}
}
