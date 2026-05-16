#include "quantos/idt.hpp"
#include "quantos/cpu.hpp"
#include "quantos/keyboard.hpp"
#include "quantos/pic.hpp"
#include "quantos/serial.hpp"
#include "quantos/syscall.hpp"
#include "quantos/terminal.hpp"
#include "quantos/timer.hpp"

#include <array>
#include <stdint.h>
#include <string_view>

namespace quantos::idt {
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

bool exception_has_error_code(uint32_t vector)
{
	return vector == 8 ||
		vector == 10 ||
		vector == 11 ||
		vector == 12 ||
		vector == 13 ||
		vector == 14 ||
		vector == 17 ||
		vector == 21 ||
		vector == 29 ||
		vector == 30;
}

void write_page_fault_summary(uint32_t error_code)
{
	terminal::write("page fault: ");
	terminal::write((error_code & 1u) != 0 ? "protection" : "not-present");
	terminal::write((error_code & 2u) != 0 ? ", write" : ", read");
	terminal::write((error_code & 4u) != 0 ? ", user" : ", supervisor");
	if ((error_code & 8u) != 0) {
		terminal::write(", reserved-bit");
	}
	if ((error_code & 16u) != 0) {
		terminal::write(", instruction-fetch");
	}
	if ((error_code & 32u) != 0) {
		terminal::write(", protection-key");
	}
	if ((error_code & 64u) != 0) {
		terminal::write(", shadow-stack");
	}
	if ((error_code & 32768u) != 0) {
		terminal::write(", sgx");
	}
	terminal::write_line("");
}

void serial_write_page_fault_summary(uint32_t error_code)
{
	serial::write("page fault: ");
	serial::write((error_code & 1u) != 0 ? "protection" : "not-present");
	serial::write((error_code & 2u) != 0 ? ", write" : ", read");
	serial::write((error_code & 4u) != 0 ? ", user" : ", supervisor");
	if ((error_code & 8u) != 0) {
		serial::write(", reserved-bit");
	}
	if ((error_code & 16u) != 0) {
		serial::write(", instruction-fetch");
	}
	if ((error_code & 32u) != 0) {
		serial::write(", protection-key");
	}
	if ((error_code & 64u) != 0) {
		serial::write(", shadow-stack");
	}
	if ((error_code & 32768u) != 0) {
		serial::write(", sgx");
	}
	serial::write("\n");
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
extern "C" void syscall128();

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
	constexpr uint8_t user_callable_interrupt_gate = 0xEE;
	set_gate(syscall::kVector, reinterpret_cast<uint32_t>(syscall128), kernel_code_selector, user_callable_interrupt_gate);

	pointer.limit = sizeof(entries) - 1;
	pointer.base = reinterpret_cast<uint32_t>(&entries);

	load_idt(&pointer);
}
}

extern "C" void exception_handler(uint32_t vector, uint32_t error_code)
{
	quantos::terminal::set_color(quantos::terminal::Color::LightRed, quantos::terminal::Color::Black);
	quantos::terminal::write("\nCPU exception: ");
	quantos::terminal::write_hex(vector);
	const std::string_view name = quantos::idt::exception_name(vector);
	if (!name.empty()) {
		quantos::terminal::write(" ");
		quantos::terminal::write(name);
	}
	if (quantos::idt::exception_has_error_code(vector)) {
		quantos::terminal::write(" error=");
		quantos::terminal::write_hex(error_code);
	}
	if (vector == 14) {
		quantos::terminal::write(" cr2=");
		quantos::terminal::write_hex(quantos::cpu::read_cr2());
	}
	quantos::terminal::write_line("");
	if (vector == 14) {
		quantos::idt::write_page_fault_summary(error_code);
	}
	quantos::serial::write("CPU exception: ");
	quantos::serial::write_hex(vector);
	if (!name.empty()) {
		quantos::serial::write(" ");
		quantos::serial::write(name);
	}
	if (quantos::idt::exception_has_error_code(vector)) {
		quantos::serial::write(" error=");
		quantos::serial::write_hex(error_code);
	}
	if (vector == 14) {
		quantos::serial::write(" cr2=");
		quantos::serial::write_hex(quantos::cpu::read_cr2());
	}
	quantos::serial::write("\n");
	if (vector == 14) {
		quantos::idt::serial_write_page_fault_summary(error_code);
	}

	for (;;) {
		asm volatile("cli; hlt");
	}
}

extern "C" void irq_handler(uint32_t irq)
{
	if (irq == 0) {
		quantos::timer::on_tick();
	} else if (irq == 1) {
		quantos::keyboard::on_interrupt();
	}

	quantos::pic::send_eoi(irq);
}
