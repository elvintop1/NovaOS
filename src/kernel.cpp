#include "quantos/boot.hpp"
#include "quantos/cpu.hpp"
#include "quantos/gdt.hpp"
#include "quantos/idt.hpp"
#include "quantos/initrd.hpp"
#include "quantos/keyboard.hpp"
#include "quantos/memory.hpp"
#include "quantos/paging.hpp"
#include "quantos/runtime.hpp"
#include "quantos/selftest.hpp"
#include "quantos/serial.hpp"
#include "quantos/shell.hpp"
#include "quantos/task.hpp"
#include "quantos/terminal.hpp"
#include "quantos/timer.hpp"
#include "quantos/user.hpp"
#include "quantos/vfs.hpp"

extern "C" void kernel_main(uint32_t multiboot_magic, uint32_t multiboot_info_addr)
{
	quantos::runtime::initialize();
	quantos::terminal::initialize();
	quantos::serial::initialize();
	quantos::serial::write("QuantOS serial log online\n");
	quantos::boot::initialize(multiboot_magic, multiboot_info_addr);
	quantos::cpu::initialize();
	quantos::user::initialize();

	quantos::terminal::write_line("QuantOS kernel started.");
	quantos::terminal::write_line("Hello from freestanding C++!");
	quantos::terminal::write("CPU: ");
	quantos::terminal::write_line(quantos::cpu::info().vendor);
	quantos::terminal::write_line("");

	quantos::gdt::initialize();
	quantos::terminal::write_line("[ok] GDT loaded");
	quantos::serial::write("[ok] GDT loaded\n");

	quantos::memory::initialize(multiboot_magic, multiboot_info_addr);
	quantos::terminal::write("[ok] Memory: ");
	quantos::terminal::write_uint(quantos::memory::info().total_kib);
	quantos::terminal::write_line(" KiB detected");
	quantos::terminal::write("     Heap: ");
	quantos::terminal::write_hex(quantos::memory::info().heap_start);
	quantos::terminal::write(" - ");
	quantos::terminal::write_hex(quantos::memory::info().heap_end);
	quantos::terminal::write_line("");

	quantos::paging::initialize(quantos::memory::info().total_kib);
	quantos::terminal::write("[ok] 4 KiB paging enabled, identity mapped ");
	quantos::terminal::write_uint(quantos::paging::mapped_mebibytes());
	quantos::terminal::write_line(" MiB");
	quantos::serial::write("[ok] Paging enabled\n");

	quantos::initrd::initialize();
	quantos::terminal::write("[ok] Initrd files: ");
	quantos::terminal::write_uint(quantos::initrd::file_count());
	quantos::terminal::write_line("");
	quantos::serial::write("[ok] Initrd parsed\n");

	quantos::vfs::initialize();
	quantos::terminal::write("[ok] VFS root: ");
	quantos::terminal::write(quantos::vfs::root_source());
	quantos::terminal::write_line("");
	quantos::serial::write("[ok] VFS mounted\n");

	quantos::idt::initialize();
	quantos::terminal::write_line("[ok] IDT loaded");
	quantos::serial::write("[ok] IDT loaded\n");

	constexpr uint32_t timer_hz = 100;
	quantos::task::initialize(timer_hz);
	quantos::terminal::write_line("[ok] Task manager online");
	quantos::serial::write("[ok] Task manager online\n");

	quantos::timer::initialize(timer_hz);
	quantos::terminal::write_line("[ok] PIT timer enabled");
	quantos::serial::write("[ok] PIT timer enabled\n");

	quantos::keyboard::initialize();
	quantos::terminal::write_line("[ok] Keyboard enabled");
	quantos::serial::write("[ok] Keyboard enabled\n");

	if (quantos::boot::has_argument("selftest")) {
		quantos::terminal::write_line("");
		quantos::terminal::write_line("[test] Boot command requested selftest.");
		quantos::selftest::run("all");
	}

	quantos::terminal::write_line("");
	quantos::terminal::write_line("Type 'help' for commands.");
	quantos::shell::start();

	asm volatile("sti");

	for (;;) {
		quantos::shell::poll();
		quantos::task::yield();
		asm volatile("hlt");
	}
}
