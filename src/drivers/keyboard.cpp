#include "quantos/keyboard.hpp"
#include "quantos/pic.hpp"
#include "quantos/port.hpp"
#include "quantos/shell.hpp"
#include "quantos/terminal.hpp"

#include <array>
#include <stdint.h>

namespace quantos::keyboard {
namespace {
constexpr std::array<char, 128> kScancodeToAscii {{
	0, 27, '1', '2', '3', '4', '5', '6',
	'7', '8', '9', '0', '-', '=', '\b', '\t',
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i',
	'o', 'p', '[', ']', '\n', 0, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',
	'\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', 0, '*',
	0, ' ', 0,
}};

constexpr std::array<char, 128> kShiftScancodeToAscii {{
	0, 27, '!', '@', '#', '$', '%', '^',
	'&', '*', '(', ')', '_', '+', '\b', '\t',
	'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I',
	'O', 'P', '{', '}', '\n', 0, 'A', 'S',
	'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',
	'"', '~', 0, '|', 'Z', 'X', 'C', 'V',
	'B', 'N', 'M', '<', '>', '?', 0, '*',
	0, ' ', 0,
}};

bool shift_down = false;
bool caps_lock = false;

bool is_letter(char character)
{
	return character >= 'a' && character <= 'z';
}

char uppercase(char character)
{
	return static_cast<char>(character - 'a' + 'A');
}

char translate(uint8_t scancode)
{
	if (scancode >= kScancodeToAscii.size()) {
		return 0;
	}

	char character = shift_down ? kShiftScancodeToAscii[scancode] : kScancodeToAscii[scancode];
	if (caps_lock && !shift_down && is_letter(character)) {
		character = uppercase(character);
	}

	if (caps_lock && shift_down && character >= 'A' && character <= 'Z') {
		character = static_cast<char>(character - 'A' + 'a');
	}

	return character;
}
}

void initialize()
{
	pic::clear_mask(1);
}

void on_interrupt()
{
	const uint8_t scancode = port::inb(0x60);
	if (scancode == 0x2A || scancode == 0x36) {
		shift_down = true;
		return;
	}

	if (scancode == 0xAA || scancode == 0xB6) {
		shift_down = false;
		return;
	}

	if ((scancode & 0x80) != 0) {
		return;
	}

	if (scancode == 0x3A) {
		caps_lock = !caps_lock;
		return;
	}

	const char character = translate(scancode);
	if (character == '\n') {
		shell::submit();
	} else if (character == '\b') {
		shell::backspace();
	} else if (character != 0) {
		shell::input(character);
	}
}
}
