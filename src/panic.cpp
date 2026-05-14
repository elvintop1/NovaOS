#include "nova/panic.hpp"
#include "nova/cpu.hpp"
#include "nova/serial.hpp"
#include "nova/terminal.hpp"

namespace nova {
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

