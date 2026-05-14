#include "nova/boot.hpp"
#include "nova/cpu.hpp"
#include "nova/gdt.hpp"
#include "nova/idt.hpp"
#include "nova/initrd.hpp"
#include "nova/keyboard.hpp"
#include "nova/memory.hpp"
#include "nova/paging.hpp"
#include "nova/runtime.hpp"
#include "nova/serial.hpp"
#include "nova/shell.hpp"
#include "nova/terminal.hpp"
#include "nova/timer.hpp"
#include "nova/vfs.hpp"

extern "C" void kernel_main(uint32_t multiboot_magic, uint32_t multiboot_info_addr)
{
	nova::runtime::initialize();
	nova::terminal::initialize();
	nova::serial::initialize();
	nova::serial::write("NovaOS serial log online\n");
	nova::boot::initialize(multiboot_magic, multiboot_info_addr);
	nova::cpu::initialize();

	nova::terminal::write_line("NovaOS kernel started.");
	nova::terminal::write_line("Hello from freestanding C++!");
	nova::terminal::write("CPU: ");
	nova::terminal::write_line(nova::cpu::info().vendor);
	nova::terminal::write_line("");

	nova::gdt::initialize();
	nova::terminal::write_line("[ok] GDT loaded");
	nova::serial::write("[ok] GDT loaded\n");

	nova::memory::initialize(multiboot_magic, multiboot_info_addr);
	nova::terminal::write("[ok] Memory: ");
	nova::terminal::write_uint(nova::memory::info().total_kib);
	nova::terminal::write_line(" KiB detected");
	nova::terminal::write("     Heap: ");
	nova::terminal::write_hex(nova::memory::info().heap_start);
	nova::terminal::write(" - ");
	nova::terminal::write_hex(nova::memory::info().heap_end);
	nova::terminal::write_line("");

	nova::paging::initialize(nova::memory::info().total_kib);
	nova::terminal::write("[ok] Paging enabled, identity mapped ");
	nova::terminal::write_uint(nova::paging::mapped_mebibytes());
	nova::terminal::write_line(" MiB");
	nova::serial::write("[ok] Paging enabled\n");

	nova::initrd::initialize();
	nova::terminal::write("[ok] Initrd files: ");
	nova::terminal::write_uint(nova::initrd::file_count());
	nova::terminal::write_line("");
	nova::serial::write("[ok] Initrd parsed\n");

	nova::vfs::initialize();
	nova::terminal::write("[ok] VFS root: ");
	nova::terminal::write(nova::vfs::root_source());
	nova::terminal::write_line("");
	nova::serial::write("[ok] VFS mounted\n");

	nova::idt::initialize();
	nova::terminal::write_line("[ok] IDT loaded");
	nova::serial::write("[ok] IDT loaded\n");

	nova::timer::initialize(100);
	nova::terminal::write_line("[ok] PIT timer enabled");
	nova::serial::write("[ok] PIT timer enabled\n");

	nova::keyboard::initialize();
	nova::terminal::write_line("[ok] Keyboard enabled");
	nova::serial::write("[ok] Keyboard enabled\n");

	nova::terminal::write_line("");
	nova::terminal::write_line("Type 'help' for commands.");
	nova::shell::start();

	asm volatile("sti");

	for (;;) {
		asm volatile("hlt");
	}
}
