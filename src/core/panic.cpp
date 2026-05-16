#include "quantos/panic.hpp"
#include "quantos/cpu.hpp"
#include "quantos/serial.hpp"
#include "quantos/terminal.hpp"

namespace quantos {
[[noreturn]] void panic(std::string_view message)
{
	terminal::set_color(terminal::Color::White, terminal::Color::Red);
	terminal::write("\nKERNEL PANIC: ");
	terminal::write_line(message);

	serial::write("KERNEL PANIC: ");
	serial::write(message);
	serial::write("\n");

	cpu::halt();
}
}

