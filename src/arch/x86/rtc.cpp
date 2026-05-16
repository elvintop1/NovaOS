#include "quantos/rtc.hpp"
#include "quantos/port.hpp"

namespace quantos::rtc {
namespace {
uint8_t read_register(uint8_t reg)
{
	port::outb(0x70, reg);
	return port::inb(0x71);
}

bool update_in_progress()
{
	return (read_register(0x0A) & 0x80) != 0;
}

uint8_t bcd_to_binary(uint8_t value)
{
	return static_cast<uint8_t>((value & 0x0F) + ((value / 16) * 10));
}
}

DateTime now()
{
	while (update_in_progress()) {
	}

	DateTime result {};
	result.second = read_register(0x00);
	result.minute = read_register(0x02);
	result.hour = read_register(0x04);
	result.day = read_register(0x07);
	result.month = read_register(0x08);
	result.year = read_register(0x09);

	const uint8_t status_b = read_register(0x0B);
	if ((status_b & 0x04) == 0) {
		result.second = bcd_to_binary(result.second);
		result.minute = bcd_to_binary(result.minute);
		result.hour = bcd_to_binary(result.hour & 0x7F) | (result.hour & 0x80);
		result.day = bcd_to_binary(result.day);
		result.month = bcd_to_binary(result.month);
		result.year = bcd_to_binary(static_cast<uint8_t>(result.year));
	}

	if ((status_b & 0x02) == 0 && (result.hour & 0x80) != 0) {
		result.hour = static_cast<uint8_t>(((result.hour & 0x7F) + 12) % 24);
	}

	result.year = static_cast<uint16_t>(2000 + result.year);
	return result;
}
}

