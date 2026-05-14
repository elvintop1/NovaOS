#include "nova/idt.hpp"
#include "nova/cpu.hpp"
#include "nova/keyboard.hpp"
#include "nova/pic.hpp"
#include "nova/serial.hpp"
#include "nova/terminal.hpp"
#include "nova/timer.hpp"

#include <array>
#include <stdint.h>
#include <string_view>

namespace nova::idt {
namespace {
struct [[gnu::packed]] Entry {
	uint16_t base_low;
	uint16_t selector;
	uint8_t zero;
	uint8_t flags;
	uint16_t base_high;
};

struct [[gnu::packed]] Pointer {
	uint16_t limit;
	uint32_t base;
};

Entry entries[256];
Pointer pointer;

constexpr std::array<std::string_view, 32> kExceptionNames {{
	"divide by zero",
	"debug",
	"non-maskable interrupt",
	"breakpoint",
	"overflow",
	"bound range exceeded",
	"invalid opcode",
	"device not available",
	"double fault",
	"coprocessor segment overrun",
	"invalid TSS",
	"segment not present",
	"stack segment fault",
	"general protection fault",
	"page fault",
	"reserved",
	"x87 floating-point exception",
	"alignment check",
	"machine check",
	"SIMD floating-point exception",
	"virtualization exception",
	"control protection exception",
	"reserved",
	"reserved",
	"reserved",
	"reserved",
	"reserved",
	"reserved",
	"hypervisor injection exception",
	"VMM communication exception",
	"security exception",
	"reserved",
}};

void set_gate(uint8_t index, uint32_t base, uint16_t selector, uint8_t flags)
{
	entries[index].base_low = base & 0xFFFF;
	entries[index].selector = selector;
	entries[index].zero = 0;
	entries[index].flags = flags;
	entries[index].base_high = (base >> 16) & 0xFFFF;
}

std::string_view exception_name(uint32_t vector)
{
	if (vector >= kExceptionNames.size()) {
		return {};
	}

	return kExceptionNames[vector];
}

}

extern "C" void load_idt(Pointer* pointer);

extern "C" void isr0();
extern "C" void isr1();
extern "C" void isr2();
extern "C" void isr3();
extern "C" void isr4();
extern "C" void isr5();
extern "C" void isr6();
extern "C" void isr7();
extern "C" void isr8();
extern "C" void isr9();
extern "C" void isr10();
extern "C" void isr11();
extern "C" void isr12();
extern "C" void isr13();
extern "C" void isr14();
extern "C" void isr15();
extern "C" void isr16();
extern "C" void isr17();
extern "C" void isr18();
extern "C" void isr19();
extern "C" void isr20();
extern "C" void isr21();
extern "C" void isr22();
extern "C" void isr23();
extern "C" void isr24();
extern "C" void isr25();
extern "C" void isr26();
extern "C" void isr27();
extern "C" void isr28();
extern "C" void isr29();
extern "C" void isr30();
extern "C" void isr31();
extern "C" void irq0();
extern "C" void irq1();

void initialize()
{
	for (auto& entry : entries) {
		entry = {};
	}

	constexpr uint16_t kernel_code_selector = 0x08;
	constexpr uint8_t interrupt_gate = 0x8E;
	void (*handlers[])() = {
		isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
		isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
		isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
		isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31,
	};

	for (uint8_t i = 0; i < 32; ++i) {
		set_gate(i, reinterpret_cast<uint32_t>(handlers[i]), kernel_code_selector, interrupt_gate);
	}

	pic::remap();
	set_gate(32, reinterpret_cast<uint32_t>(irq0), kernel_code_selector, interrupt_gate);
	set_gate(33, reinterpret_cast<uint32_t>(irq1), kernel_code_selector, interrupt_gate);

	pointer.limit = sizeof(entries) - 1;
	pointer.base = reinterpret_cast<uint32_t>(&entries);

	load_idt(&pointer);
}
}

extern "C" void exception_handler(uint32_t vector)
{
	nova::terminal::set_color(nova::terminal::Color::LightRed, nova::terminal::Color::Black);
	nova::terminal::write("\nCPU exception: ");
	nova::terminal::write_hex(vector);
	const std::string_view name = nova::idt::exception_name(vector);
	if (!name.empty()) {
		nova::terminal::write(" ");
		nova::terminal::write(name);
	}
	if (vector == 14) {
		nova::terminal::write(" cr2=");
		nova::terminal::write_hex(nova::cpu::read_cr2());
	}
	nova::terminal::write_line("");
	nova::serial::write("CPU exception: ");
	nova::serial::write_hex(vector);
	if (!name.empty()) {
		nova::serial::write(" ");
		nova::serial::write(name);
	}
	if (vector == 14) {
		nova::serial::write(" cr2=");
		nova::serial::write_hex(nova::cpu::read_cr2());
	}
	nova::serial::write("\n");

	for (;;) {
		asm volatile("cli; hlt");
	}
}

extern "C" void irq_handler(uint32_t irq)
{
	if (irq == 0) {
		nova::timer::on_tick();
	} else if (irq == 1) {
		nova::keyboard::on_interrupt();
	}

	nova::pic::send_eoi(irq);
}
