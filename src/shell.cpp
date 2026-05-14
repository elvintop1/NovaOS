#include "nova/boot.hpp"
#include "nova/cpu.hpp"
#include "nova/initrd.hpp"
#include "nova/shell.hpp"
#include "nova/memory.hpp"
#include "nova/panic.hpp"
#include "nova/paging.hpp"
#include "nova/rtc.hpp"
#include "nova/serial.hpp"
#include "nova/terminal.hpp"
#include "nova/timer.hpp"
#include "nova/vfs.hpp"

#include <array>
#include <stddef.h>
#include <string_view>

namespace nova::shell {
namespace {
constexpr size_t kLineCapacity = 128;
char line[kLineCapacity];
size_t line_length = 0;
void* last_allocation = nullptr;

using CommandHandler = void (*)(std::string_view args);

struct Command {
	std::string_view name;
	std::string_view description;
	CommandHandler handler;
};

void reset_line()
{
	for (size_t i = 0; i < kLineCapacity; ++i) {
		line[i] = '\0';
	}
	line_length = 0;
}

void prompt()
{
	terminal::set_color(terminal::Color::LightCyan, terminal::Color::Black);
	terminal::write("nova> ");
	terminal::set_color(terminal::Color::LightGreen, terminal::Color::Black);
}

void print_memory()
{
	const auto& mem = memory::info();
	terminal::write("total=");
	terminal::write_uint(mem.total_kib);
	terminal::write(" KiB, heap=");
	terminal::write_hex(mem.heap_start);
	terminal::write("-");
	terminal::write_hex(mem.heap_end);
	terminal::write(", used=");
	terminal::write_uint(mem.heap_used);
	terminal::write_line(" bytes");
}

std::string_view trim_left(std::string_view text)
{
	size_t index = 0;
	while (index < text.size() && text[index] == ' ') {
		++index;
	}
	return text.substr(index);
}

std::string_view first_token(std::string_view text)
{
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == ' ') {
			return text.substr(0, i);
		}
	}
	return text;
}

std::string_view rest_after_token(std::string_view text)
{
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == ' ') {
			return trim_left(text.substr(i + 1));
		}
	}
	return {};
}

bool parse_uint(std::string_view text, uint32_t& value)
{
	text = trim_left(text);
	if (text.empty()) {
		return false;
	}

	uint32_t result = 0;
	for (char character : text) {
		if (character < '0' || character > '9') {
			return false;
		}

		const uint32_t digit = static_cast<uint32_t>(character - '0');
		const uint32_t next = result * 10 + digit;
		if (next < result) {
			return false;
		}
		result = next;
	}

	value = result;
	return true;
}

void command_help(std::string_view args);
void command_mem(std::string_view args);
void command_ls(std::string_view args);
void command_cat(std::string_view args);
void command_stat(std::string_view args);
void command_mounts(std::string_view args);
void command_ticks(std::string_view args);
void command_uptime(std::string_view args);
void command_time(std::string_view args);
void command_cpu(std::string_view args);
void command_sysinfo(std::string_view args);
void command_clear(std::string_view args);
void command_about(std::string_view args);
void command_boot(std::string_view args);
void command_halt(std::string_view args);
void command_reboot(std::string_view args);
void command_alloc(std::string_view args);
void command_free(std::string_view args);
void command_frame(std::string_view args);
void command_frames(std::string_view args);
void command_paging(std::string_view args);
void command_serial(std::string_view args);
void command_echo(std::string_view args);
void command_panic(std::string_view args);

constexpr std::array<Command, 24> kCommands {{
	{"help", "show available commands", command_help},
	{"boot", "show Multiboot bootloader information", command_boot},
	{"cpu", "show CPU vendor and feature bits", command_cpu},
	{"sysinfo", "show kernel system summary", command_sysinfo},
	{"mem", "show memory and heap usage", command_mem},
	{"ls", "list initrd files", command_ls},
	{"cat", "print VFS file: cat <path>", command_cat},
	{"stat", "show VFS file metadata: stat <path>", command_stat},
	{"mounts", "show mounted filesystems", command_mounts},
	{"frames", "show physical frame allocator status", command_frames},
	{"frame", "allocate one 4 KiB physical frame", command_frame},
	{"paging", "show paging status", command_paging},
	{"ticks", "show timer ticks since boot", command_ticks},
	{"uptime", "show uptime in seconds", command_uptime},
	{"time", "read CMOS RTC date/time", command_time},
	{"clear", "clear the VGA terminal", command_clear},
	{"about", "show kernel information", command_about},
	{"alloc", "allocate heap bytes: alloc [bytes]", command_alloc},
	{"free", "free the last heap allocation", command_free},
	{"serial", "write a test message to COM1", command_serial},
	{"echo", "print arguments back to the terminal", command_echo},
	{"panic", "test the kernel panic path", command_panic},
	{"halt", "stop the CPU", command_halt},
	{"reboot", "restart through the keyboard controller", command_reboot},
}};

std::string_view current_line()
{
	return {line, line_length};
}

void command_help(std::string_view)
{
	for (const auto& command : kCommands) {
		terminal::write(command.name);
		terminal::write(" - ");
		terminal::write_line(command.description);
	}
}

void command_mem(std::string_view)
{
	print_memory();
}

void command_ls(std::string_view)
{
	if (!vfs::is_mounted()) {
		terminal::write_line("root filesystem is not mounted");
		return;
	}

	for (uint32_t i = 0; i < vfs::file_count(); ++i) {
		const vfs::File* file = vfs::file_at(i);
		if (file == nullptr) {
			continue;
		}

		terminal::write(file->name);
		terminal::write("  ");
		terminal::write_uint(file->size);
		terminal::write_line(" bytes");
	}
}

void command_cat(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: cat <path>");
		return;
	}

	const vfs::File* file = vfs::find(args);
	if (file == nullptr) {
		terminal::write("file not found: ");
		terminal::write_line(args);
		return;
	}

	terminal::write(std::string_view(reinterpret_cast<const char*>(file->data), file->size));
	if (file->size == 0 || file->data[file->size - 1] != '\n') {
		terminal::write_line("");
	}
}

void command_stat(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: stat <path>");
		return;
	}

	const vfs::File* file = vfs::find(args);
	if (file == nullptr) {
		terminal::write("file not found: ");
		terminal::write_line(args);
		return;
	}

	terminal::write("name=");
	terminal::write(file->name);
	terminal::write(", size=");
	terminal::write_uint(file->size);
	terminal::write(", data=");
	terminal::write_hex(reinterpret_cast<uint32_t>(file->data));
	terminal::write_line("");
}

void command_mounts(std::string_view)
{
	terminal::write("/");
	terminal::write(" -> ");
	terminal::write(vfs::root_source());
	terminal::write(" (");
	terminal::write_uint(vfs::file_count());
	terminal::write_line(" files)");
}

void command_ticks(std::string_view)
{
	terminal::write("ticks=");
	terminal::write_uint(timer::ticks());
	terminal::write(", hz=");
	terminal::write_uint(timer::frequency());
	terminal::write_line("");
}

void command_uptime(std::string_view)
{
	terminal::write("uptime=");
	terminal::write_uint(timer::uptime_seconds());
	terminal::write_line(" seconds");
}

void command_time(std::string_view)
{
	const rtc::DateTime now = rtc::now();
	terminal::write_uint(now.year);
	terminal::write("-");
	if (now.month < 10) {
		terminal::put('0');
	}
	terminal::write_uint(now.month);
	terminal::write("-");
	if (now.day < 10) {
		terminal::put('0');
	}
	terminal::write_uint(now.day);
	terminal::write(" ");
	if (now.hour < 10) {
		terminal::put('0');
	}
	terminal::write_uint(now.hour);
	terminal::write(":");
	if (now.minute < 10) {
		terminal::put('0');
	}
	terminal::write_uint(now.minute);
	terminal::write(":");
	if (now.second < 10) {
		terminal::put('0');
	}
	terminal::write_uint(now.second);
	terminal::write_line("");
}

void command_cpu(std::string_view)
{
	const auto& cpu_info = cpu::info();
	terminal::write("vendor=");
	terminal::write(cpu_info.vendor);
	terminal::write(", edx=");
	terminal::write_hex(cpu_info.features_edx);
	terminal::write(", ecx=");
	terminal::write_hex(cpu_info.features_ecx);
	terminal::write_line("");
	terminal::write("features:");
	if (cpu_info.has_tsc) {
		terminal::write(" tsc");
	}
	if (cpu_info.has_msr) {
		terminal::write(" msr");
	}
	if (cpu_info.has_pse) {
		terminal::write(" pse");
	}
	if (cpu_info.has_apic) {
		terminal::write(" apic");
	}
	terminal::write_line("");
}

void command_sysinfo(std::string_view)
{
	const auto& mem = memory::info();
	terminal::write("NovaOS cpu=");
	terminal::write(cpu::info().vendor);
	terminal::write(", ram=");
	terminal::write_uint(mem.total_kib);
	terminal::write_line(" KiB");
	terminal::write("heap_used=");
	terminal::write_uint(mem.heap_used);
	terminal::write(", free_frames=");
	terminal::write_uint(mem.free_frames);
	terminal::write(", paging=");
	terminal::write(paging::is_enabled() ? "on" : "off");
	terminal::write_line("");
	terminal::write("vfs=");
	terminal::write(vfs::root_source());
	terminal::write(", files=");
	terminal::write_uint(vfs::file_count());
	terminal::write(", uptime=");
	terminal::write_uint(timer::uptime_seconds());
	terminal::write_line(" seconds");
}

void command_clear(std::string_view)
{
	terminal::clear();
}

void command_about(std::string_view)
{
	terminal::write_line("NovaOS: a tiny freestanding C++ kernel.");
	terminal::write_line("Uses freestanding-safe STL pieces: std::array and std::string_view.");
}

void command_boot(std::string_view)
{
	const auto& info = boot::info();
	terminal::write("multiboot=");
	terminal::write(boot::has_valid_multiboot() ? "valid" : "invalid");
	terminal::write(", magic=");
	terminal::write_hex(info.magic);
	terminal::write(", flags=");
	terminal::write_hex(info.flags);
	terminal::write_line("");
	terminal::write("modules=");
	terminal::write_uint(info.modules_count);
	terminal::write(", modules_addr=");
	terminal::write_hex(info.modules_addr);
	terminal::write(", mmap=");
	terminal::write_hex(info.mmap_addr);
	terminal::write(" + ");
	terminal::write_uint(info.mmap_length);
	terminal::write_line(" bytes");
}

void command_halt(std::string_view)
{
	terminal::write_line("CPU halted.");
	cpu::halt();
}

void command_reboot(std::string_view)
{
	terminal::write_line("Rebooting...");
	cpu::reboot();
}

void command_alloc(std::string_view args)
{
	uint32_t bytes = 64;
	if (!args.empty() && !parse_uint(args, bytes)) {
		terminal::write_line("usage: alloc [decimal-bytes]");
		return;
	}

	if (bytes == 0) {
		terminal::write_line("allocation size must be greater than zero");
		return;
	}

	void* block = memory::allocate(bytes, 16);
	if (block == nullptr) {
		terminal::write_line("allocation failed");
		return;
	}

	terminal::write("allocated ");
	terminal::write_uint(bytes);
	terminal::write(" bytes at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(block));
	terminal::write_line("");
	last_allocation = block;
}

void command_free(std::string_view)
{
	if (last_allocation == nullptr) {
		terminal::write_line("no saved allocation to free");
		return;
	}

	memory::deallocate(last_allocation);
	terminal::write("freed allocation at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(last_allocation));
	terminal::write_line("");
	last_allocation = nullptr;
}

void command_frames(std::string_view)
{
	const auto& mem = memory::info();
	terminal::write("frames total=");
	terminal::write_uint(mem.total_frames);
	terminal::write(", used=");
	terminal::write_uint(mem.used_frames);
	terminal::write(", free=");
	terminal::write_uint(mem.free_frames);
	terminal::write_line("");
}

void command_frame(std::string_view)
{
	const uintptr_t frame = memory::allocate_frame();
	if (frame == 0) {
		terminal::write_line("no free physical frames");
		return;
	}

	terminal::write("allocated frame ");
	terminal::write_hex(static_cast<uint32_t>(frame));
	terminal::write_line("");
}

void command_paging(std::string_view)
{
	terminal::write("paging=");
	terminal::write(paging::is_enabled() ? "on" : "off");
	terminal::write(", mapped=");
	terminal::write_uint(paging::mapped_mebibytes());
	terminal::write_line(" MiB");
}

void command_serial(std::string_view)
{
	if (!serial::is_ready()) {
		terminal::write_line("serial port is not ready");
		return;
	}

	serial::write("serial command from NovaOS shell\n");
	terminal::write_line("serial message written to COM1");
}

void command_echo(std::string_view args)
{
	terminal::write_line(args);
}

void command_panic(std::string_view args)
{
	if (args.empty()) {
		panic("manual panic from shell");
	}

	panic(args);
}

void execute()
{
	if (line_length == 0) {
		return;
	}

	const std::string_view input = trim_left(current_line());
	const std::string_view name = first_token(input);
	const std::string_view args = rest_after_token(input);
	for (const auto& command : kCommands) {
		if (name == command.name) {
			command.handler(args);
			return;
		}
	}

	terminal::set_color(terminal::Color::Yellow, terminal::Color::Black);
	terminal::write("unknown command: ");
	terminal::write_line(name);
	terminal::set_color(terminal::Color::LightGreen, terminal::Color::Black);
}
}

void start()
{
	reset_line();
	prompt();
}

void input(char character)
{
	if (line_length + 1 >= kLineCapacity) {
		return;
	}

	line[line_length++] = character;
	line[line_length] = '\0';
	terminal::put(character);
}

void backspace()
{
	if (line_length == 0) {
		return;
	}

	line[--line_length] = '\0';
	terminal::put('\b');
}

void submit()
{
	terminal::put('\n');
	execute();
	reset_line();
	prompt();
}
}
