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
#include <new>
#include <stddef.h>
#include <string_view>

namespace nova::shell {
namespace {
constexpr size_t kLineCapacity = 128;
constexpr size_t kAllocationSlots = 16;
char line[kLineCapacity];
size_t line_length = 0;
uint32_t next_allocation_id = 1;
uint32_t last_allocation_id = 0;

struct AllocationSlot {
	bool used;
	uint32_t id;
	void* pointer;
	uint32_t bytes;
	uint32_t alignment;
};

std::array<AllocationSlot, kAllocationSlots> allocations {};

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
	terminal::write(", free=");
	terminal::write_uint(mem.heap_free);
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

bool normalize_alignment(uint32_t& alignment)
{
	if (alignment < 16) {
		alignment = 16;
	}
	return (alignment & (alignment - 1)) == 0 && alignment <= 4096;
}

AllocationSlot* find_allocation(uint32_t id)
{
	for (auto& slot : allocations) {
		if (slot.used && slot.id == id) {
			return &slot;
		}
	}
	return nullptr;
}

AllocationSlot* free_allocation_slot()
{
	for (auto& slot : allocations) {
		if (!slot.used) {
			return &slot;
		}
	}
	return nullptr;
}

AllocationSlot* latest_allocation()
{
	if (last_allocation_id != 0) {
		AllocationSlot* slot = find_allocation(last_allocation_id);
		if (slot != nullptr) {
			return slot;
		}
	}

	AllocationSlot* latest = nullptr;
	for (auto& slot : allocations) {
		if (slot.used && (latest == nullptr || slot.id > latest->id)) {
			latest = &slot;
		}
	}
	return latest;
}

void refresh_last_allocation()
{
	last_allocation_id = 0;
	for (const auto& slot : allocations) {
		if (slot.used && slot.id > last_allocation_id) {
			last_allocation_id = slot.id;
		}
	}
}

AllocationSlot* remember_allocation(void* pointer, uint32_t bytes, uint32_t alignment)
{
	AllocationSlot* slot = free_allocation_slot();
	if (slot == nullptr) {
		return nullptr;
	}

	slot->used = true;
	slot->id = next_allocation_id++;
	if (next_allocation_id == 0) {
		next_allocation_id = 1;
	}
	slot->pointer = pointer;
	slot->bytes = bytes;
	slot->alignment = alignment;
	last_allocation_id = slot->id;
	return slot;
}

void clear_allocation_slot(AllocationSlot& slot)
{
	slot.used = false;
	slot.id = 0;
	slot.pointer = nullptr;
	slot.bytes = 0;
	slot.alignment = 0;
	refresh_last_allocation();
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
void command_heap(std::string_view args);
void command_heapcheck(std::string_view args);
void command_halt(std::string_view args);
void command_reboot(std::string_view args);
void command_alloc(std::string_view args);
void command_calloc(std::string_view args);
void command_realloc(std::string_view args);
void command_allocs(std::string_view args);
void command_free(std::string_view args);
void command_newtest(std::string_view args);
void command_frame(std::string_view args);
void command_frames(std::string_view args);
void command_paging(std::string_view args);
void command_serial(std::string_view args);
void command_echo(std::string_view args);
void command_panic(std::string_view args);

constexpr std::array<Command, 30> kCommands {{
	{"help", "show available commands", command_help},
	{"boot", "show Multiboot bootloader information", command_boot},
	{"cpu", "show CPU vendor and feature bits", command_cpu},
	{"sysinfo", "show kernel system summary", command_sysinfo},
	{"mem", "show memory and heap usage", command_mem},
	{"heap", "show dynamic allocator statistics", command_heap},
	{"heapcheck", "validate dynamic allocator metadata", command_heapcheck},
	{"ls", "list VFS directory: ls [path]", command_ls},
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
	{"alloc", "allocate heap bytes: alloc [bytes] [align]", command_alloc},
	{"calloc", "allocate zeroed heap bytes: calloc <count> <bytes> [align]", command_calloc},
	{"realloc", "resize allocation: realloc <id> <bytes> [align]", command_realloc},
	{"allocs", "list shell-tracked heap allocations", command_allocs},
	{"free", "free heap allocation: free [id]", command_free},
	{"newtest", "exercise C++ new[] and delete[]: newtest [count]", command_newtest},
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

struct ListContext {
	uint32_t entries;
};

bool print_directory_entry(const vfs::DirectoryEntry& entry, void* context)
{
	auto* list = static_cast<ListContext*>(context);
	if (list != nullptr) {
		++list->entries;
	}

	terminal::write(entry.name);
	if (entry.kind == vfs::NodeKind::Directory) {
		terminal::write_line("/  <dir>");
		return true;
	}

	terminal::write("  ");
	terminal::write_uint(entry.size);
	terminal::write_line(" bytes");
	return true;
}

bool count_directory_entry(const vfs::DirectoryEntry&, void* context)
{
	auto* list = static_cast<ListContext*>(context);
	if (list != nullptr) {
		++list->entries;
	}
	return true;
}

void command_ls(std::string_view args)
{
	if (!vfs::is_mounted()) {
		terminal::write_line("root filesystem is not mounted");
		return;
	}

	args = trim_left(args);
	const std::string_view path = args.empty() ? std::string_view {"/"} : args;
	ListContext context {0};
	if (!vfs::list_directory(path, print_directory_entry, &context)) {
		terminal::write("directory not found: ");
		terminal::write_line(path);
		return;
	}

	if (context.entries == 0) {
		terminal::write_line("(empty)");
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
	if (file != nullptr) {
		terminal::write("type=file, name=");
		terminal::write(file->name);
		terminal::write(", size=");
		terminal::write_uint(file->size);
		terminal::write(", data=");
		terminal::write_hex(reinterpret_cast<uint32_t>(file->data));
		terminal::write_line("");
		return;
	}

	if (!vfs::directory_exists(args)) {
		terminal::write("path not found: ");
		terminal::write_line(args);
		return;
	}

	ListContext context {0};
	vfs::list_directory(args, count_directory_entry, &context);
	terminal::write("type=directory, name=");
	terminal::write(args);
	terminal::write(", entries=");
	terminal::write_uint(context.entries);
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

void command_heap(std::string_view)
{
	const auto& mem = memory::info();
	terminal::write("heap=");
	terminal::write_hex(mem.heap_start);
	terminal::write("-");
	terminal::write_hex(mem.heap_end);
	terminal::write(", current=");
	terminal::write_hex(mem.heap_current);
	terminal::write(", capacity=");
	terminal::write_uint(mem.heap_capacity);
	terminal::write_line(" bytes");

	terminal::write("used=");
	terminal::write_uint(mem.heap_used);
	terminal::write(", reserved=");
	terminal::write_uint(mem.heap_reserved);
	terminal::write(", free=");
	terminal::write_uint(mem.heap_free);
	terminal::write(", largest=");
	terminal::write_uint(mem.heap_largest_free);
	terminal::write_line(" bytes");

	terminal::write("blocks=");
	terminal::write_uint(mem.heap_blocks);
	terminal::write(", free_blocks=");
	terminal::write_uint(mem.heap_free_blocks);
	terminal::write(", allocations=");
	terminal::write_uint(mem.heap_allocations);
	terminal::write_line("");
}

void command_heapcheck(std::string_view)
{
	terminal::write("heap metadata: ");
	terminal::write_line(memory::validate_heap() ? "ok" : "corrupt");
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
	uint32_t alignment = 16;

	args = trim_left(args);
	if (!args.empty()) {
		const std::string_view bytes_text = first_token(args);
		if (!parse_uint(bytes_text, bytes)) {
			terminal::write_line("usage: alloc [decimal-bytes] [power-of-two-align]");
			return;
		}

		const std::string_view rest = rest_after_token(args);
		if (!rest.empty()) {
			const std::string_view alignment_text = first_token(rest);
			if (!parse_uint(alignment_text, alignment) || !rest_after_token(rest).empty()) {
				terminal::write_line("usage: alloc [decimal-bytes] [power-of-two-align]");
				return;
			}
		}
	}

	if (!normalize_alignment(alignment)) {
		terminal::write_line("alignment must be a power of two from 16 to 4096");
		return;
	}

	if (bytes == 0) {
		terminal::write_line("allocation size must be greater than zero");
		return;
	}

	void* block = memory::allocate(bytes, alignment);
	if (block == nullptr) {
		terminal::write_line("allocation failed");
		return;
	}

	AllocationSlot* slot = remember_allocation(block, bytes, alignment);
	if (slot == nullptr) {
		memory::deallocate(block);
		terminal::write_line("allocation table is full");
		return;
	}

	terminal::write("#");
	terminal::write_uint(slot->id);
	terminal::write(" ");
	terminal::write("allocated ");
	terminal::write_uint(bytes);
	terminal::write(" bytes align ");
	terminal::write_uint(alignment);
	terminal::write(" at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(block));
	terminal::write_line("");
}

void command_calloc(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: calloc <count> <decimal-bytes> [power-of-two-align]");
		return;
	}

	uint32_t count = 0;
	uint32_t bytes = 0;
	uint32_t alignment = 16;
	const std::string_view count_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view bytes_text = first_token(rest);
	rest = rest_after_token(rest);

	if (!parse_uint(count_text, count) || !parse_uint(bytes_text, bytes)) {
		terminal::write_line("usage: calloc <count> <decimal-bytes> [power-of-two-align]");
		return;
	}

	if (!rest.empty()) {
		const std::string_view alignment_text = first_token(rest);
		if (!parse_uint(alignment_text, alignment) || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: calloc <count> <decimal-bytes> [power-of-two-align]");
			return;
		}
	}

	if (count == 0 || bytes == 0) {
		terminal::write_line("count and allocation size must be greater than zero");
		return;
	}

	if (!normalize_alignment(alignment)) {
		terminal::write_line("alignment must be a power of two from 16 to 4096");
		return;
	}

	void* block = memory::allocate_zeroed(count, bytes, alignment);
	if (block == nullptr) {
		terminal::write_line("zeroed allocation failed");
		return;
	}

	AllocationSlot* slot = remember_allocation(block, static_cast<uint32_t>(memory::allocation_size(block)), alignment);
	if (slot == nullptr) {
		memory::deallocate(block);
		terminal::write_line("allocation table is full");
		return;
	}

	terminal::write("#");
	terminal::write_uint(slot->id);
	terminal::write(" zeroed ");
	terminal::write_uint(count);
	terminal::write(" x ");
	terminal::write_uint(bytes);
	terminal::write(" bytes at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(block));
	terminal::write_line("");
}

void command_realloc(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: realloc <id> <decimal-bytes> [power-of-two-align]");
		return;
	}

	uint32_t id = 0;
	uint32_t bytes = 0;
	const std::string_view id_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view bytes_text = first_token(rest);
	rest = rest_after_token(rest);

	if (!parse_uint(id_text, id) || !parse_uint(bytes_text, bytes)) {
		terminal::write_line("usage: realloc <id> <decimal-bytes> [power-of-two-align]");
		return;
	}

	AllocationSlot* slot = find_allocation(id);
	if (slot == nullptr) {
		terminal::write("allocation not found: #");
		terminal::write_uint(id);
		terminal::write_line("");
		return;
	}

	uint32_t alignment = slot->alignment;
	if (!rest.empty()) {
		const std::string_view alignment_text = first_token(rest);
		if (!parse_uint(alignment_text, alignment) || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: realloc <id> <decimal-bytes> [power-of-two-align]");
			return;
		}
	}

	if (!normalize_alignment(alignment)) {
		terminal::write_line("alignment must be a power of two from 16 to 4096");
		return;
	}

	void* old_pointer = slot->pointer;
	void* next = memory::reallocate(slot->pointer, bytes, alignment);
	if (next == nullptr && bytes != 0) {
		terminal::write_line("reallocation failed");
		return;
	}

	if (bytes == 0) {
		terminal::write("freed #");
		terminal::write_uint(slot->id);
		terminal::write(" at ");
		terminal::write_hex(reinterpret_cast<uint32_t>(old_pointer));
		terminal::write_line("");
		clear_allocation_slot(*slot);
		return;
	}

	slot->pointer = next;
	slot->bytes = bytes;
	slot->alignment = alignment;
	last_allocation_id = slot->id;

	terminal::write("reallocated #");
	terminal::write_uint(slot->id);
	terminal::write(" ");
	terminal::write_hex(reinterpret_cast<uint32_t>(old_pointer));
	terminal::write(" -> ");
	terminal::write_hex(reinterpret_cast<uint32_t>(next));
	terminal::write(", bytes=");
	terminal::write_uint(bytes);
	terminal::write_line("");
}

void command_allocs(std::string_view)
{
	uint32_t count = 0;
	for (const auto& slot : allocations) {
		if (!slot.used) {
			continue;
		}

		++count;
		terminal::write("#");
		terminal::write_uint(slot.id);
		terminal::write(" ptr=");
		terminal::write_hex(reinterpret_cast<uint32_t>(slot.pointer));
		terminal::write(", bytes=");
		terminal::write_uint(static_cast<uint32_t>(memory::allocation_size(slot.pointer)));
		terminal::write(", align=");
		terminal::write_uint(slot.alignment);
		terminal::write_line("");
	}

	if (count == 0) {
		terminal::write_line("(no tracked allocations)");
	}
}

void command_free(std::string_view args)
{
	args = trim_left(args);

	AllocationSlot* slot = nullptr;
	if (args.empty()) {
		slot = latest_allocation();
	} else {
		uint32_t id = 0;
		if (!parse_uint(first_token(args), id) || !rest_after_token(args).empty()) {
			terminal::write_line("usage: free [id]");
			return;
		}
		slot = find_allocation(id);
	}

	if (slot == nullptr) {
		terminal::write_line("no tracked allocation to free");
		return;
	}

	const uint32_t id = slot->id;
	void* pointer = slot->pointer;
	memory::deallocate(pointer);
	clear_allocation_slot(*slot);

	terminal::write("freed #");
	terminal::write_uint(id);
	terminal::write(" at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(pointer));
	terminal::write_line("");
}

void command_newtest(std::string_view args)
{
	uint32_t count = 8;
	args = trim_left(args);
	if (!args.empty()) {
		const std::string_view count_text = first_token(args);
		if (!parse_uint(count_text, count) || !rest_after_token(args).empty()) {
			terminal::write_line("usage: newtest [decimal-count]");
			return;
		}
	}

	if (count == 0 || count > 1024) {
		terminal::write_line("count must be between 1 and 1024");
		return;
	}

	uint32_t* values = new (std::nothrow) uint32_t[count];
	if (values == nullptr) {
		terminal::write_line("new[] allocation failed");
		return;
	}

	uint32_t checksum = 0;
	for (uint32_t i = 0; i < count; ++i) {
		values[i] = i * 3 + 1;
		checksum += values[i];
	}

	terminal::write("new[] allocated ");
	terminal::write_uint(count);
	terminal::write(" uint32_t at ");
	terminal::write_hex(reinterpret_cast<uint32_t>(values));
	terminal::write(", checksum=");
	terminal::write_uint(checksum);
	terminal::write_line("");

	delete[] values;
	terminal::write_line("new[] released");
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
