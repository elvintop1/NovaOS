#include "quantos/serial.hpp"
#include "quantos/port.hpp"

namespace quantos::serial {
namespace {
constexpr uint16_t kCom1 = 0x3F8;
bool ready = false;

bool transmit_empty()
{
	return (port::inb(kCom1 + 5) & 0x20) != 0;
}
}

bool initialize()
{
	port::outb(kCom1 + 1, 0x00);
	port::outb(kCom1 + 3, 0x80);
	port::outb(kCom1 + 0, 0x03);
	port::outb(kCom1 + 1, 0x00);
	port::outb(kCom1 + 3, 0x03);
	port::outb(kCom1 + 2, 0xC7);
	port::outb(kCom1 + 4, 0x0B);
	port::outb(kCom1 + 4, 0x0F);
	ready = true;
	return true;
}

bool is_ready()
{
	return ready;
}

void write(char character)
{
	if (!ready) {
		return;
	}

	for (uint32_t spin = 0; spin < 100000 && !transmit_empty(); ++spin) {
	}

	port::outb(kCom1, static_cast<uint8_t>(character));
}

void write(const char* text)
{
	for (size_t i = 0; text[i] != '\0'; ++i) {
		if (text[i] == '\n') {
			write('\r');
		}
		write(text[i]);
	}
}

void write(std::string_view text)
{
	for (char character : text) {
		if (character == '\n') {
			write('\r');
		}
		write(character);
	}
}

void write_hex(uint32_t value)
{
	const char* digits = "0123456789ABCDEF";
	write("0x");

	for (int shift = 28; shift >= 0; shift -= 4) {
		write(digits[(value >> shift) & 0xF]);
	}
}
}
