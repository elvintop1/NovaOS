#include "quantos/boot.hpp"
#include "quantos/cpu.hpp"
#include "quantos/initrd.hpp"
#include "quantos/log.hpp"
#include "quantos/shell.hpp"
#include "quantos/memory.hpp"
#include "quantos/panic.hpp"
#include "quantos/paging.hpp"
#include "quantos/resource.hpp"
#include "quantos/rtc.hpp"
#include "quantos/security.hpp"
#include "quantos/selftest.hpp"
#include "quantos/serial.hpp"
#include "quantos/syscall.hpp"
#include "quantos/terminal.hpp"
#include "quantos/task.hpp"
#include "quantos/timer.hpp"
#include "quantos/user.hpp"
#include "quantos/vfs.hpp"

#include <array>
#include <new>
#include <stddef.h>
#include <string_view>

namespace quantos::shell {
namespace {
constexpr size_t kLineCapacity = 256;
constexpr size_t kPathCapacity = 128;
constexpr size_t kAllocationSlots = 16;
constexpr uintptr_t kShellVirtualBase = 0x40000000u;
constexpr uintptr_t kShellVirtualLimit = kShellVirtualBase + 1024u * 1024u;
char line[kLineCapacity];
char current_directory[kPathCapacity];
size_t line_length = 0;
bool line_ready = false;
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

size_t bounded_length(const char* text, size_t max_length)
{
	size_t length = 0;
	while (length < max_length && text[length] != '\0') {
		++length;
	}
	return length;
}

std::string_view working_directory()
{
	return {current_directory, bounded_length(current_directory, sizeof(current_directory))};
}

void print_path(std::string_view path)
{
	terminal::write("/");
	if (!path.empty()) {
		terminal::write(path);
	}
}

void prompt()
{
	terminal::set_color(terminal::Color::LightCyan, terminal::Color::Black);
	terminal::write(user::current().name);
	terminal::write("@");
	terminal::write("QuantOS:");
	print_path(working_directory());
	terminal::write("> ");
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

bool append_path_segment(char* output, size_t output_size, size_t& length, std::string_view segment)
{
	if (segment.empty() || segment == ".") {
		return true;
	}

	if (segment == "..") {
		while (length > 0 && output[length - 1] != '/') {
			--length;
		}
		if (length > 0) {
			--length;
		}
		output[length] = '\0';
		return true;
	}

	const size_t separator = length == 0 ? 0 : 1;
	if (length + separator + segment.size() >= output_size) {
		return false;
	}

	if (separator != 0) {
		output[length++] = '/';
	}
	for (char character : segment) {
		output[length++] = character;
	}
	output[length] = '\0';
	return true;
}

bool append_path_parts(char* output, size_t output_size, size_t& length, std::string_view path)
{
	size_t index = 0;
	while (index < path.size()) {
		while (index < path.size() && path[index] == '/') {
			++index;
		}

		const size_t start = index;
		while (index < path.size() && path[index] != '/') {
			++index;
		}

		if (!append_path_segment(output, output_size, length, path.substr(start, index - start))) {
			return false;
		}
	}
	return true;
}

bool resolve_path(std::string_view path, char* output, size_t output_size, std::string_view& resolved)
{
	path = trim_left(path);
	if (output_size == 0) {
		return false;
	}

	size_t length = 0;
	output[0] = '\0';
	if (path.empty() || path[0] != '/') {
		const std::string_view cwd = working_directory();
		if (cwd.size() >= output_size) {
			return false;
		}
		for (size_t i = 0; i < cwd.size(); ++i) {
			output[i] = cwd[i];
		}
		length = cwd.size();
		output[length] = '\0';
	}

	if (!append_path_parts(output, output_size, length, path)) {
		return false;
	}

	resolved = {output, length};
	return true;
}

bool set_working_directory(std::string_view path)
{
	if (path.size() >= sizeof(current_directory)) {
		return false;
	}

	for (size_t i = 0; i < path.size(); ++i) {
		current_directory[i] = path[i];
	}
	current_directory[path.size()] = '\0';
	return true;
}

std::string_view basename(std::string_view path)
{
	size_t start = 0;
	for (size_t i = 0; i < path.size(); ++i) {
		if (path[i] == '/') {
			start = i + 1;
		}
	}
	return path.substr(start);
}

bool join_child_path(std::string_view directory, std::string_view child, char* output, size_t output_size, std::string_view& joined)
{
	size_t length = 0;
	if (output_size == 0 || directory.size() >= output_size) {
		return false;
	}

	for (size_t i = 0; i < directory.size(); ++i) {
		output[i] = directory[i];
	}
	length = directory.size();
	output[length] = '\0';
	if (!append_path_segment(output, output_size, length, child)) {
		return false;
	}
	joined = {output, length};
	return true;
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

bool parse_number(std::string_view text, uint32_t& value)
{
	text = trim_left(text);
	if (text.empty()) {
		return false;
	}

	uint32_t base = 10;
	if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
		base = 16;
		text = text.substr(2);
		if (text.empty()) {
			return false;
		}
	}

	uint32_t result = 0;
	for (char character : text) {
		uint32_t digit = 0;
		if (character >= '0' && character <= '9') {
			digit = static_cast<uint32_t>(character - '0');
		} else if (base == 16 && character >= 'a' && character <= 'f') {
			digit = static_cast<uint32_t>(character - 'a') + 10u;
		} else if (base == 16 && character >= 'A' && character <= 'F') {
			digit = static_cast<uint32_t>(character - 'A') + 10u;
		} else {
			return false;
		}

		if (digit >= base || result > (0xFFFFFFFFu - digit) / base) {
			return false;
		}
		result = result * base + digit;
	}

	value = result;
	return true;
}

bool parse_octal_mode(std::string_view text, uint16_t& mode)
{
	text = trim_left(text);
	if (text.empty() || text.size() > 4) {
		return false;
	}

	uint16_t result = 0;
	for (char character : text) {
		if (character < '0' || character > '7') {
			return false;
		}
		result = static_cast<uint16_t>((result << 3) + static_cast<uint16_t>(character - '0'));
	}
	if (result > 07777) {
		return false;
	}

	mode = result;
	return true;
}

void write_octal_mode(uint16_t mode)
{
	terminal::put('0');
	for (int shift = 9; shift >= 0; shift -= 3) {
		const uint16_t digit = static_cast<uint16_t>((mode >> shift) & 07u);
		terminal::put(static_cast<char>('0' + digit));
	}
}

void write_mode_string(vfs::NodeKind kind, uint16_t mode)
{
	terminal::put(kind == vfs::NodeKind::Directory ? 'd' : '-');
	constexpr uint16_t bits[] {
		vfs::kModeOwnerRead,
		vfs::kModeOwnerWrite,
		vfs::kModeOwnerExecute,
		vfs::kModeGroupRead,
		vfs::kModeGroupWrite,
		vfs::kModeGroupExecute,
		vfs::kModeOtherRead,
		vfs::kModeOtherWrite,
		vfs::kModeOtherExecute,
	};
	constexpr char labels[] {'r', 'w', 'x', 'r', 'w', 'x', 'r', 'w', 'x'};
	for (size_t i = 0; i < 9; ++i) {
		terminal::put((mode & bits[i]) != 0 ? labels[i] : '-');
	}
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
void command_whoami(std::string_view args);
void command_id(std::string_view args);
void command_login(std::string_view args);
void command_users(std::string_view args);
void command_caps(std::string_view args);
void command_capcheck(std::string_view args);
void command_capdrop(std::string_view args);
void command_capreset(std::string_view args);
void command_audit(std::string_view args);
void command_limits(std::string_view args);
void command_limitset(std::string_view args);
void command_pwd(std::string_view args);
void command_cd(std::string_view args);
void command_mem(std::string_view args);
void command_ls(std::string_view args);
void command_dir(std::string_view args);
void command_cat(std::string_view args);
void command_type(std::string_view args);
void command_stat(std::string_view args);
void command_mounts(std::string_view args);
void command_chmod(std::string_view args);
void command_chown(std::string_view args);
void command_mkdir(std::string_view args);
void command_rmdir(std::string_view args);
void command_touch(std::string_view args);
void command_write(std::string_view args);
void command_append(std::string_view args);
void command_cp(std::string_view args);
void command_copy(std::string_view args);
void command_mv(std::string_view args);
void command_move(std::string_view args);
void command_rm(std::string_view args);
void command_del(std::string_view args);
void command_ramfs(std::string_view args);
void command_ticks(std::string_view args);
void command_uptime(std::string_view args);
void command_time(std::string_view args);
void command_date(std::string_view args);
void command_cpu(std::string_view args);
void command_sysinfo(std::string_view args);
void command_systeminfo(std::string_view args);
void command_hostname(std::string_view args);
void command_layout(std::string_view args);
void command_sysctl(std::string_view args);
void command_sw_vers(std::string_view args);
void command_devices(std::string_view args);
void command_proc(std::string_view args);
void command_dmesg(std::string_view args);
void command_log(std::string_view args);
void command_ps(std::string_view args);
void command_tasklist(std::string_view args);
void command_jobs(std::string_view args);
void command_top(std::string_view args);
void command_sched(std::string_view args);
void command_run(std::string_view args);
void command_syscall(std::string_view args);
void command_nice(std::string_view args);
void command_renice(std::string_view args);
void command_kill(std::string_view args);
void command_taskkill(std::string_view args);
void command_sleep(std::string_view args);
void command_reap(std::string_view args);
void command_clear(std::string_view args);
void command_about(std::string_view args);
void command_uname(std::string_view args);
void command_ver(std::string_view args);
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
void command_vaddr(std::string_view args);
void command_vmap(std::string_view args);
void command_vunmap(std::string_view args);
void command_vmaptest(std::string_view args);
void command_serial(std::string_view args);
void command_echo(std::string_view args);
void command_selftest(std::string_view args);
void command_panic(std::string_view args);

constexpr Command kCommands[] {
	{"help", "show available commands", command_help},
	{"whoami", "show current user", command_whoami},
	{"id", "show current uid/gid", command_id},
	{"login", "switch session user: login <root|user|guest>", command_login},
	{"users", "list local accounts", command_users},
	{"caps", "show current security capabilities", command_caps},
	{"capcheck", "audit a capability check: capcheck <capability>", command_capcheck},
	{"capdrop", "drop current session capability: capdrop <capability>", command_capdrop},
	{"capreset", "reset current session capabilities", command_capreset},
	{"audit", "show security audit summary", command_audit},
	{"limits", "show current resource limits", command_limits},
	{"limitset", "set user resource limit: limitset <user> <kind> <value>", command_limitset},
	{"pwd", "show current directory", command_pwd},
	{"cd", "change directory: cd <path>", command_cd},
	{"boot", "show Multiboot bootloader information", command_boot},
	{"cpu", "show CPU vendor and feature bits", command_cpu},
	{"sysinfo", "show kernel system summary", command_sysinfo},
	{"systeminfo", "Windows-style alias for sysinfo", command_systeminfo},
	{"hostname", "show kernel hostname", command_hostname},
	{"layout", "show kernel source/module layout", command_layout},
	{"sysctl", "BSD/macOS-style kernel settings: sysctl [-a|key]", command_sysctl},
	{"sw_vers", "macOS-style product version summary", command_sw_vers},
	{"devices", "list devfs or print a device: devices [name]", command_devices},
	{"proc", "list procfs or print procfs file: proc [name]", command_proc},
	{"dmesg", "show or clear kernel event log: dmesg [-c]", command_dmesg},
	{"log", "write kernel log entry: log <debug|info|warn|error> <message>", command_log},
	{"ps", "list kernel tasks", command_ps},
	{"tasklist", "Windows-style alias for ps", command_tasklist},
	{"jobs", "shell-style alias for ps", command_jobs},
	{"top", "show scheduler summary and task table", command_top},
	{"sched", "show scheduler counters", command_sched},
	{"run", "start demo task: run <counter|clock|checksum|io|demo> [seconds]", command_run},
	{"nice", "set task priority: nice <pid> <0-31>", command_nice},
	{"renice", "alias for nice <pid> <0-31>", command_renice},
	{"syscall", "test int 0x80 ABI: syscall <getpid|uid|gid|login|spawn|kill|sleep|reap|priority|setpriority>", command_syscall},
	{"kill", "stop a task: kill <pid>", command_kill},
	{"taskkill", "Windows-style task stop: taskkill [/pid] <pid>", command_taskkill},
	{"sleep", "pause task: sleep <pid> <seconds>", command_sleep},
	{"reap", "remove stopped tasks from the table", command_reap},
	{"mem", "show memory and heap usage", command_mem},
	{"heap", "show dynamic allocator statistics", command_heap},
	{"heapcheck", "validate dynamic allocator metadata", command_heapcheck},
	{"ls", "list VFS directory: ls [path]", command_ls},
	{"dir", "Windows-style alias for ls", command_dir},
	{"cat", "print VFS file: cat <path>", command_cat},
	{"type", "Windows-style alias for cat", command_type},
	{"stat", "show VFS file metadata: stat <path>", command_stat},
	{"mounts", "show mounted filesystems", command_mounts},
	{"chmod", "change ramfs permissions: chmod <mode> <path>", command_chmod},
	{"chown", "change ramfs owner: chown <user|uid> <path>", command_chown},
	{"mkdir", "create RAM directory: mkdir <path>", command_mkdir},
	{"rmdir", "remove empty RAM directory: rmdir <path>", command_rmdir},
	{"touch", "create an empty RAM file: touch <path>", command_touch},
	{"write", "write RAM file: write <path> <text>", command_write},
	{"append", "append RAM file: append <path> <text>", command_append},
	{"cp", "copy file into RAM overlay: cp <src> <dst>", command_cp},
	{"copy", "Windows-style alias for cp", command_copy},
	{"mv", "rename RAM file: mv <src> <dst>", command_mv},
	{"move", "Windows-style alias for mv", command_move},
	{"rm", "remove RAM file: rm <path>", command_rm},
	{"del", "Windows-style alias for rm", command_del},
	{"ramfs", "show writable RAM filesystem stats", command_ramfs},
	{"frames", "show physical frame allocator status", command_frames},
	{"frame", "allocate one 4 KiB physical frame", command_frame},
	{"paging", "show paging status", command_paging},
	{"vaddr", "translate virtual address: vaddr <addr>", command_vaddr},
	{"vmap", "map high page: vmap <virt> <phys>", command_vmap},
	{"vunmap", "unmap high virtual page: vunmap <virt>", command_vunmap},
	{"vmaptest", "map a frame and verify virtual memory", command_vmaptest},
	{"ticks", "show timer ticks since boot", command_ticks},
	{"uptime", "show uptime in seconds", command_uptime},
	{"time", "read CMOS RTC date/time", command_time},
	{"date", "Windows/Linux-style alias for time", command_date},
	{"clear", "clear the VGA terminal", command_clear},
	{"about", "show kernel information", command_about},
	{"uname", "show QuantOS kernel name", command_uname},
	{"ver", "show QuantOS initrd version", command_ver},
	{"alloc", "allocate heap bytes: alloc [bytes] [align]", command_alloc},
	{"calloc", "allocate zeroed heap bytes: calloc <count> <bytes> [align]", command_calloc},
	{"realloc", "resize allocation: realloc <id> <bytes> [align]", command_realloc},
	{"allocs", "list shell-tracked heap allocations", command_allocs},
	{"free", "free heap allocation: free [id]", command_free},
	{"newtest", "exercise C++ new[] and delete[]: newtest [count]", command_newtest},
	{"serial", "write a test message to COM1", command_serial},
	{"echo", "print arguments back to the terminal", command_echo},
	{"selftest", "run kernel tests: selftest [all|boot|vfs|devfs|log|security|limits|procfs|users|tasks|syscall]", command_selftest},
	{"panic", "test the kernel panic path", command_panic},
	{"halt", "stop the CPU", command_halt},
	{"reboot", "restart through the keyboard controller", command_reboot},
};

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

void command_whoami(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: whoami");
		return;
	}
	terminal::write_line(user::current().name);
}

void command_id(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: id");
		return;
	}

	terminal::write("uid=");
	terminal::write_uint(user::uid());
	terminal::write("(");
	terminal::write(user::current().name);
	terminal::write(") gid=");
	terminal::write_uint(user::gid());
	terminal::write("(");
	terminal::write(user::name_for_gid(user::gid()));
	terminal::write(")");
	if (user::is_root()) {
		terminal::write(" admin");
	}
	terminal::write_line("");
}

void command_login(std::string_view args)
{
	args = trim_left(args);
	const std::string_view name = first_token(args);
	if (name.empty() || !rest_after_token(args).empty()) {
		terminal::write_line("usage: login <root|user|guest>");
		return;
	}

	if (!security::switch_user(name)) {
		terminal::write_line("login failed; unknown user or missing user-switch capability");
		return;
	}

	if (!set_working_directory(user::current().home)) {
		set_working_directory({});
	}
	terminal::write("logged in as ");
	terminal::write_line(user::current().name);
}

void command_users(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: users");
		return;
	}

	for (uint32_t i = 0; i < user::account_count(); ++i) {
		const user::Account* account = user::account_at(i);
		if (account == nullptr) {
			continue;
		}
		terminal::write(account->name);
		terminal::write(" uid=");
		terminal::write_uint(account->uid);
		terminal::write(" gid=");
		terminal::write_uint(account->gid);
		terminal::write(" home=/");
		terminal::write(account->home);
		if (account->administrator) {
			terminal::write(" admin");
		}
		if (account->uid == user::uid()) {
			terminal::write(" *");
		}
		terminal::write_line("");
	}
}

void print_capabilities(uint32_t mask)
{
	uint32_t printed = 0;
	for (uint32_t i = 0; i < security::capability_count(); ++i) {
		const security::Capability capability = security::capability_at(i);
		if ((mask & static_cast<uint32_t>(capability)) == 0) {
			continue;
		}
		if (printed != 0) {
			terminal::write(",");
		}
		terminal::write(security::name(capability));
		++printed;
	}
	if (printed == 0) {
		terminal::write("(none)");
	}
}

void command_caps(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: caps");
		return;
	}

	terminal::write("user=");
	terminal::write(user::current().name);
	terminal::write(" base=");
	print_capabilities(security::base_mask());
	terminal::write(" effective=");
	print_capabilities(security::current_mask());
	terminal::write_line("");
}

void command_capcheck(std::string_view args)
{
	args = trim_left(args);
	security::Capability capability {};
	if (args.empty() || !rest_after_token(args).empty() || !security::parse_capability(first_token(args), capability)) {
		terminal::write_line("usage: capcheck <inspect|file-write|device-write|log-write|task-manage|user-switch|system-admin>");
		return;
	}

	const bool ok = security::require(capability, "shell.capcheck", security::name(capability));
	terminal::write(security::name(capability));
	terminal::write(": ");
	terminal::write_line(ok ? "allowed" : "denied");
}

void command_capdrop(std::string_view args)
{
	args = trim_left(args);
	security::Capability capability {};
	if (args.empty() || !rest_after_token(args).empty() || !security::parse_capability(first_token(args), capability)) {
		terminal::write_line("usage: capdrop <capability>");
		return;
	}

	if (!security::drop(capability)) {
		terminal::write_line("capability was not present");
		return;
	}
	terminal::write("dropped ");
	terminal::write_line(security::name(capability));
}

void command_capreset(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: capreset");
		return;
	}
	security::reset();
	terminal::write_line("capabilities reset");
}

void command_audit(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: audit");
		return;
	}

	terminal::write("allowed=");
	terminal::write_uint(security::allow_count());
	terminal::write(", denied=");
	terminal::write_uint(security::deny_count());
	terminal::write(", last=");
	terminal::write(security::last_decision());
	terminal::write(" action=");
	terminal::write(security::last_action());
	terminal::write(" target=");
	terminal::write_line(security::last_target());
}

void command_limits(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: limits");
		return;
	}
	command_cat("/proc/limits");
}

void command_pwd(std::string_view)
{
	print_path(working_directory());
	terminal::write_line("");
}

void command_cd(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		command_pwd({});
		return;
	}
	if (!rest_after_token(args).empty()) {
		terminal::write_line("usage: cd <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	if (!vfs::directory_exists(path)) {
		terminal::write("directory not found: ");
		print_path(path);
		terminal::write_line("");
		return;
	}
	if (!set_working_directory(path)) {
		terminal::write_line("path is too long");
	}
}

void command_mem(std::string_view)
{
	print_memory();
}

struct ListContext {
	uint32_t entries;
	bool long_format;
};

bool print_directory_entry(const vfs::DirectoryEntry& entry, void* context)
{
	auto* list = static_cast<ListContext*>(context);
	if (list != nullptr) {
		++list->entries;
	}

	if (list != nullptr && list->long_format) {
		write_mode_string(entry.kind, entry.mode);
		terminal::write(" ");
		terminal::write(user::name_for_uid(entry.uid));
		terminal::write(":");
		terminal::write(user::name_for_gid(entry.gid));
		terminal::write(" ");
		terminal::write_uint(entry.size);
		terminal::write(" ");
	}

	terminal::write(entry.name);
	if (entry.kind == vfs::NodeKind::Directory) {
		terminal::write_line("/  <dir>");
		return true;
	}

	if (list != nullptr && list->long_format) {
		terminal::write_line("");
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
	bool long_format = false;
	if (first_token(args) == "-l") {
		long_format = true;
		args = rest_after_token(args);
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(args, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	ListContext context {0, long_format};
	if (!vfs::list_directory(path, print_directory_entry, &context)) {
		terminal::write("directory not found: ");
		print_path(path);
		terminal::write_line("");
		return;
	}

	if (context.entries == 0) {
		terminal::write_line("(empty)");
	}
}

void command_dir(std::string_view args)
{
	command_ls(args);
}

void command_cat(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: cat <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path) || !rest_after_token(args).empty()) {
		terminal::write_line("usage: cat <path>");
		return;
	}

	const vfs::File* file = vfs::find(path);
	if (file == nullptr) {
		terminal::write("file not found: ");
		print_path(path);
		terminal::write_line("");
		return;
	}

	terminal::write(std::string_view(reinterpret_cast<const char*>(file->data), file->size));
	if (file->size == 0 || file->data[file->size - 1] != '\n') {
		terminal::write_line("");
	}
}

void command_type(std::string_view args)
{
	command_cat(args);
}

void command_stat(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		terminal::write_line("usage: stat <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path) || !rest_after_token(args).empty()) {
		terminal::write_line("usage: stat <path>");
		return;
	}

	vfs::Metadata metadata {};
	if (!vfs::metadata(path, metadata)) {
		terminal::write("path not found: ");
		print_path(path);
		terminal::write_line("");
		return;
	}

	terminal::write("type=");
	terminal::write(metadata.kind == vfs::NodeKind::Directory ? "directory" : "file");
	terminal::write(", name=");
	print_path(path);
	if (metadata.kind == vfs::NodeKind::Directory) {
		ListContext context {0, false};
		vfs::list_directory(path, count_directory_entry, &context);
		terminal::write(", entries=");
		terminal::write_uint(context.entries);
	} else {
		terminal::write(", size=");
		terminal::write_uint(metadata.size);
	}
	terminal::write(", mode=");
	write_octal_mode(metadata.mode);
	terminal::write(" ");
	write_mode_string(metadata.kind, metadata.mode);
	terminal::write(", owner=");
	terminal::write(user::name_for_uid(metadata.uid));
	terminal::write(":");
	terminal::write(user::name_for_gid(metadata.gid));
	terminal::write(", writable=");
	terminal::write(metadata.writable ? "yes" : "no");
	terminal::write_line("");
}

void command_mounts(std::string_view)
{
	terminal::write("/");
	terminal::write(" -> ");
	terminal::write(vfs::root_source());
	terminal::write(" (");
	terminal::write_uint(vfs::file_count());
	terminal::write(" files, ");
	terminal::write_uint(vfs::ram_directory_count());
	terminal::write_line(" ram dirs)");
}

void command_chmod(std::string_view args)
{
	args = trim_left(args);
	const std::string_view mode_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view path_text = first_token(rest);
	rest = rest_after_token(rest);

	uint16_t mode = 0;
	if (!parse_octal_mode(mode_text, mode) || path_text.empty() || !rest.empty()) {
		terminal::write_line("usage: chmod <octal-mode> <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(path_text, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}

	if (!vfs::chmod(path, mode)) {
		terminal::write_line("chmod failed; only owner/root can change ramfs permissions");
		return;
	}

	terminal::write("mode ");
	write_octal_mode(mode);
	terminal::write(" ");
	print_path(path);
	terminal::write_line("");
}

bool resolve_uid(std::string_view text, uint32_t& uid, uint32_t& gid)
{
	const user::Account* account = user::find(text);
	if (account != nullptr) {
		uid = account->uid;
		gid = account->gid;
		return true;
	}

	if (!parse_uint(text, uid)) {
		return false;
	}
	gid = uid;
	return true;
}

void command_limitset(std::string_view args)
{
	args = trim_left(args);
	const std::string_view owner_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view kind_text = first_token(rest);
	rest = rest_after_token(rest);
	const std::string_view value_text = first_token(rest);
	rest = rest_after_token(rest);

	uint32_t uid = 0;
	uint32_t gid = 0;
	uint32_t value = 0;
	resource::Kind kind {};
	if (owner_text.empty()
		|| kind_text.empty()
		|| value_text.empty()
		|| !rest.empty()
		|| !resolve_uid(owner_text, uid, gid)
		|| !resource::parse_kind(kind_text, kind)
		|| !parse_uint(value_text, value)) {
		terminal::write_line("usage: limitset <root|user|guest|uid> <ram-files|ram-dirs|ram-bytes|tasks> <value>");
		return;
	}

	(void)gid;
	if (!resource::set_limit(uid, kind, value)) {
		terminal::write_line("limitset failed; requires system-admin capability and a known local user");
		return;
	}

	terminal::write("limit updated for uid ");
	terminal::write_uint(uid);
	terminal::write(" ");
	terminal::write(resource::name(kind));
	terminal::write("=");
	terminal::write_uint(value);
	terminal::write_line("");
}

void command_chown(std::string_view args)
{
	args = trim_left(args);
	const std::string_view owner_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view path_text = first_token(rest);
	rest = rest_after_token(rest);

	uint32_t uid = 0;
	uint32_t gid = 0;
	if (!resolve_uid(owner_text, uid, gid) || path_text.empty() || !rest.empty()) {
		terminal::write_line("usage: chown <user|uid> <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(path_text, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}

	if (!vfs::chown(path, uid, gid)) {
		terminal::write_line("chown failed; root can change owner of ramfs nodes only");
		return;
	}

	terminal::write("owner ");
	terminal::write(user::name_for_uid(uid));
	terminal::write(":");
	terminal::write(user::name_for_gid(gid));
	terminal::write(" ");
	print_path(path);
	terminal::write_line("");
}

void command_mkdir(std::string_view args)
{
	args = trim_left(args);
	if (args.empty() || !rest_after_token(args).empty()) {
		terminal::write_line("usage: mkdir <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	if (!vfs::create_directory(path)) {
		terminal::write_line("mkdir failed; path may already exist or ramfs directory table is full");
		return;
	}

	terminal::write("created directory ");
	print_path(path);
	terminal::write_line("");
}

void command_rmdir(std::string_view args)
{
	args = trim_left(args);
	if (args.empty() || !rest_after_token(args).empty()) {
		terminal::write_line("usage: rmdir <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	if (!vfs::remove_directory(path)) {
		terminal::write_line("rmdir failed; only empty ramfs directories can be removed");
		return;
	}

	terminal::write("removed directory ");
	print_path(path);
	terminal::write_line("");
}

void command_touch(std::string_view args)
{
	args = trim_left(args);
	if (args.empty() || !rest_after_token(args).empty()) {
		terminal::write_line("usage: touch <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(first_token(args), path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	if (vfs::find(path) == nullptr && !vfs::write_file(path, {})) {
		terminal::write_line("touch failed");
		return;
	}

	terminal::write("touched ");
	print_path(path);
	terminal::write_line("");
}

void command_write(std::string_view args)
{
	args = trim_left(args);
	const std::string_view path_text = first_token(args);
	if (path_text.empty()) {
		terminal::write_line("usage: write <path> <text>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(path_text, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	const std::string_view contents = rest_after_token(args);
	if (!vfs::write_file(path, contents)) {
		terminal::write_line("write failed");
		return;
	}

	terminal::write("wrote ");
	terminal::write_uint(static_cast<uint32_t>(contents.size()));
	terminal::write(" bytes to ");
	print_path(path);
	terminal::write_line("");
}

void command_append(std::string_view args)
{
	args = trim_left(args);
	const std::string_view path_text = first_token(args);
	if (path_text.empty()) {
		terminal::write_line("usage: append <path> <text>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(path_text, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	const std::string_view contents = rest_after_token(args);
	if (!vfs::append_file(path, contents)) {
		terminal::write_line("append failed");
		return;
	}

	terminal::write("appended ");
	terminal::write_uint(static_cast<uint32_t>(contents.size()));
	terminal::write(" bytes to ");
	print_path(path);
	terminal::write_line("");
}

bool resolve_copy_destination(std::string_view source, std::string_view destination, char* output, size_t output_size, std::string_view& resolved)
{
	if (!resolve_path(destination, output, output_size, resolved)) {
		return false;
	}
	if (!vfs::directory_exists(resolved)) {
		return true;
	}

	return join_child_path(resolved, basename(source), output, output_size, resolved);
}

void command_cp(std::string_view args)
{
	args = trim_left(args);
	const std::string_view source_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view destination_text = first_token(rest);
	rest = rest_after_token(rest);
	if (source_text.empty() || destination_text.empty() || !rest.empty()) {
		terminal::write_line("usage: cp <source> <destination>");
		return;
	}

	char source_buffer[kPathCapacity];
	char destination_buffer[kPathCapacity];
	std::string_view source;
	std::string_view destination;
	if (!resolve_path(source_text, source_buffer, sizeof(source_buffer), source)
		|| !resolve_copy_destination(source, destination_text, destination_buffer, sizeof(destination_buffer), destination)) {
		terminal::write_line("path is too long");
		return;
	}

	if (!vfs::copy_file(source, destination)) {
		terminal::write_line("copy failed");
		return;
	}

	print_path(source);
	terminal::write(" -> ");
	print_path(destination);
	terminal::write_line("");
}

void command_copy(std::string_view args)
{
	command_cp(args);
}

void command_mv(std::string_view args)
{
	args = trim_left(args);
	const std::string_view source_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view destination_text = first_token(rest);
	rest = rest_after_token(rest);
	if (source_text.empty() || destination_text.empty() || !rest.empty()) {
		terminal::write_line("usage: mv <source> <destination>");
		return;
	}

	char source_buffer[kPathCapacity];
	char destination_buffer[kPathCapacity];
	std::string_view source;
	std::string_view destination;
	if (!resolve_path(source_text, source_buffer, sizeof(source_buffer), source)
		|| !resolve_copy_destination(source, destination_text, destination_buffer, sizeof(destination_buffer), destination)) {
		terminal::write_line("path is too long");
		return;
	}

	if (!vfs::rename_file(source, destination)) {
		terminal::write_line("move failed; only ramfs files can be renamed");
		return;
	}

	print_path(source);
	terminal::write(" -> ");
	print_path(destination);
	terminal::write_line("");
}

void command_move(std::string_view args)
{
	command_mv(args);
}

void command_rm(std::string_view args)
{
	args = trim_left(args);
	const std::string_view path_text = first_token(args);
	if (path_text.empty() || !rest_after_token(args).empty()) {
		terminal::write_line("usage: rm <path>");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	if (!resolve_path(path_text, path_buffer, sizeof(path_buffer), path)) {
		terminal::write_line("path is too long");
		return;
	}
	if (!vfs::remove_file(path)) {
		terminal::write_line("remove failed; only ramfs files can be removed");
		return;
	}

	terminal::write("removed ");
	print_path(path);
	terminal::write_line("");
}

void command_del(std::string_view args)
{
	command_rm(args);
}

void command_ramfs(std::string_view)
{
	terminal::write("ramfs files=");
	terminal::write_uint(vfs::ram_file_count());
	terminal::write(", dirs=");
	terminal::write_uint(vfs::ram_directory_count());
	terminal::write(", bytes=");
	terminal::write_uint(vfs::ram_bytes());
	terminal::write_line("");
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

void command_date(std::string_view args)
{
	command_time(args);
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
	terminal::write("QuantOS cpu=");
	terminal::write(cpu::info().vendor);
	terminal::write(", ram=");
	terminal::write_uint(mem.total_kib);
	terminal::write_line(" KiB");
	terminal::write("user=");
	terminal::write(user::current().name);
	terminal::write(", uid=");
	terminal::write_uint(user::uid());
	terminal::write_line("");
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
	terminal::write(", ramfs=");
	terminal::write_uint(vfs::ram_file_count());
	terminal::write(" files/");
	terminal::write_uint(vfs::ram_directory_count());
	terminal::write(" dirs");
	terminal::write(", tasks=");
	terminal::write_uint(task::task_count());
	terminal::write("/");
	terminal::write_uint(task::max_tasks());
	terminal::write(", uptime=");
	terminal::write_uint(timer::uptime_seconds());
	terminal::write_line(" seconds");
}

void command_systeminfo(std::string_view args)
{
	command_sysinfo(args);
}

void command_hostname(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: hostname");
		return;
	}
	terminal::write_line("quantos");
}

void command_layout(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: layout");
		return;
	}

	terminal::write_line("arch/x86: boot metadata, CPU, GDT, IDT, PIC, PIT, RTC");
	terminal::write_line("core: kernel entry, panic path, kernel event log");
	terminal::write_line("drivers: VGA terminal, COM1 serial, PS/2 keyboard");
	terminal::write_line("fs: initrd, VFS, ramfs, devfs, procfs");
	terminal::write_line("lib: freestanding C++ runtime and string primitives");
	terminal::write_line("memory: physical frames, heap, paging");
	terminal::write_line("process: users, tasks, syscall ABI");
	terminal::write_line("security: capabilities, audit policy, resource limits");
	terminal::write_line("shell: command surface");
	terminal::write_line("test: in-kernel regression suites");
}

void print_sysctl_value(std::string_view key)
{
	const auto& mem = memory::info();
	if (key == "kern.ostype") {
		terminal::write_line("QuantOS");
	} else if (key == "kern.osrelease") {
		terminal::write_line("0.1-devfs");
	} else if (key == "kern.hostname") {
		terminal::write_line("quantos");
	} else if (key == "kern.sched") {
		terminal::write_line("cooperative-priority-threads");
	} else if (key == "kern.user") {
		terminal::write_line(user::current().name);
	} else if (key == "kern.layout") {
		terminal::write_line("arch/x86,core,drivers,fs,lib,memory,process,security,shell,test");
	} else if (key == "security.model") {
		terminal::write_line("capability+unix-mode-bits");
	} else if (key == "resource.model") {
		terminal::write_line("per-user-ramfs-and-task-quotas");
	} else if (key == "vfs.filesystems") {
		terminal::write_line("initrd,ramfs,devfs,procfs,securityfs,resourcefs");
	} else if (key == "kern.boottime_ticks") {
		terminal::write_uint(timer::ticks());
		terminal::write_line("");
	} else if (key == "kern.tasks") {
		terminal::write_uint(task::task_count());
		terminal::write_line("");
	} else if (key == "hw.memsize_kib") {
		terminal::write_uint(mem.total_kib);
		terminal::write_line("");
	} else {
		terminal::write("unknown sysctl: ");
		terminal::write_line(key);
	}
}

void command_sysctl(std::string_view args)
{
	args = trim_left(args);
	if (args.empty() || args == "-a") {
		constexpr std::string_view keys[] {
			"kern.ostype",
			"kern.osrelease",
			"kern.hostname",
			"kern.sched",
			"kern.user",
			"kern.layout",
			"security.model",
			"resource.model",
			"vfs.filesystems",
			"kern.boottime_ticks",
			"kern.tasks",
			"hw.memsize_kib",
		};

		for (std::string_view key : keys) {
			terminal::write(key);
			terminal::write(": ");
			print_sysctl_value(key);
		}
		return;
	}

	const std::string_view key = first_token(args);
	if (!rest_after_token(args).empty()) {
		terminal::write_line("usage: sysctl [-a|key]");
		return;
	}

	terminal::write(key);
	terminal::write(": ");
	print_sysctl_value(key);
}

void command_sw_vers(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: sw_vers");
		return;
	}

	terminal::write_line("ProductName:\tQuantOS");
	terminal::write_line("ProductVersion:\t0.1-devfs");
	terminal::write_line("BuildVersion:\tQTOS-DEVFS-I386");
}

void command_devices(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		command_ls("/dev");
		return;
	}

	if (!rest_after_token(args).empty()) {
		terminal::write_line("usage: devices [name]");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	std::string_view name = first_token(args);
	if (name.size() > 0 && name[0] == '/') {
		if (!resolve_path(name, path_buffer, sizeof(path_buffer), path)) {
			terminal::write_line("path is too long");
			return;
		}
	} else {
		if (!join_child_path("dev", name, path_buffer, sizeof(path_buffer), path)) {
			terminal::write_line("path is too long");
			return;
		}
	}

	char absolute_path[kPathCapacity];
	if (path.size() + 1 >= sizeof(absolute_path)) {
		terminal::write_line("path is too long");
		return;
	}

	absolute_path[0] = '/';
	for (size_t i = 0; i < path.size(); ++i) {
		absolute_path[i + 1] = path[i];
	}
	absolute_path[path.size() + 1] = '\0';
	command_cat(std::string_view(absolute_path, path.size() + 1));
}

void command_proc(std::string_view args)
{
	args = trim_left(args);
	if (args.empty()) {
		command_ls("/proc");
		return;
	}

	if (!rest_after_token(args).empty()) {
		terminal::write_line("usage: proc [name]");
		return;
	}

	char path_buffer[kPathCapacity];
	std::string_view path;
	std::string_view name = first_token(args);
	if (name.size() > 0 && name[0] == '/') {
		if (!resolve_path(name, path_buffer, sizeof(path_buffer), path)) {
			terminal::write_line("path is too long");
			return;
		}
	} else {
		if (!join_child_path("proc", name, path_buffer, sizeof(path_buffer), path)) {
			terminal::write_line("path is too long");
			return;
		}
	}

	char absolute_path[kPathCapacity];
	if (path.size() + 1 >= sizeof(absolute_path)) {
		terminal::write_line("path is too long");
		return;
	}

	absolute_path[0] = '/';
	for (size_t i = 0; i < path.size(); ++i) {
		absolute_path[i + 1] = path[i];
	}
	absolute_path[path.size() + 1] = '\0';
	command_cat(std::string_view(absolute_path, path.size() + 1));
}

void command_dmesg(std::string_view args)
{
	args = trim_left(args);
	if (args == "-c") {
		log::clear();
		terminal::write_line("kernel log cleared");
		return;
	}
	if (!args.empty()) {
		terminal::write_line("usage: dmesg [-c]");
		return;
	}

	command_cat("/proc/kmsg");
}

void command_log(std::string_view args)
{
	args = trim_left(args);
	const std::string_view level = first_token(args);
	const std::string_view message = rest_after_token(args);
	if (level.empty() || message.empty()) {
		terminal::write_line("usage: log <debug|info|warn|error> <message>");
		return;
	}

	if (level == "debug") {
		log::debug(message);
	} else if (level == "info") {
		log::info(message);
	} else if (level == "warn") {
		log::warn(message);
	} else if (level == "error") {
		log::error(message);
	} else {
		terminal::write_line("usage: log <debug|info|warn|error> <message>");
		return;
	}

	terminal::write_line("logged");
}

void print_task_row(const task::Task& item)
{
	terminal::write("pid=");
	terminal::write_uint(item.pid);
	terminal::write(" uid=");
	terminal::write_uint(item.uid);
	terminal::write(" state=");
	terminal::write(task::state_name(item.state));
	terminal::write(" program=");
	terminal::write(task::program_name(item.program));
	terminal::write(" prio=");
	terminal::write_uint(item.priority);
	terminal::write(" cpu=");
	terminal::write_uint(item.cpu_ticks);
	terminal::write(" work=");
	terminal::write_uint(item.work_units);
	terminal::write(" events=");
	terminal::write_uint(item.events);
	terminal::write(" stack=");
	terminal::write_uint(item.stack_bytes / 1024);
	terminal::write("K");
	terminal::write(" name=");
	terminal::write(std::string_view(item.name, bounded_length(item.name, sizeof(item.name))));
	if (item.runtime_limit_ticks != 0) {
		terminal::write(" limit=");
		terminal::write_uint(item.runtime_limit_ticks / task::timer_frequency());
		terminal::write("s");
	}
	if (item.state == task::State::Stopped) {
		terminal::write(" exit=");
		terminal::write_uint(item.exit_code);
	}
	terminal::write_line("");
}

void command_ps(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: ps");
		return;
	}

	for (uint32_t i = 0; i < task::max_tasks(); ++i) {
		const task::Task* item = task::task_at(i);
		if (item != nullptr) {
			print_task_row(*item);
		}
	}
}

void command_tasklist(std::string_view args)
{
	command_ps(args);
}

void command_jobs(std::string_view args)
{
	command_ps(args);
}

void command_sched(std::string_view)
{
	terminal::write("current_pid=");
	terminal::write_uint(task::current_pid());
	terminal::write(", mode=cooperative-priority");
	terminal::write(", tasks=");
	terminal::write_uint(task::task_count());
	terminal::write("/");
	terminal::write_uint(task::max_tasks());
	terminal::write(", runnable=");
	terminal::write_uint(task::runnable_count());
	terminal::write(", switches=");
	terminal::write_uint(task::context_switches());
	terminal::write(", hz=");
	terminal::write_uint(task::timer_frequency());
	terminal::write(", prio=");
	terminal::write_uint(task::kIdlePriority);
	terminal::write("-");
	terminal::write_uint(task::kMaxPriority);
	terminal::write(" default=");
	terminal::write_uint(task::kDefaultPriority);
	terminal::write_line("");
}

void command_top(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: top");
		return;
	}

	command_sched({});
	command_ps({});
}

void print_spawn_result(const task::SpawnResult& result)
{
	if (!result.ok) {
		terminal::write_line(result.message);
		return;
	}

	terminal::write("started pid=");
	terminal::write_uint(result.pid);
	terminal::write_line("");
}

void command_run(std::string_view args)
{
	if (!security::require(security::Capability::TaskManage, "shell.run", "task")) {
		terminal::write_line("run denied; missing task-manage capability");
		return;
	}

	args = trim_left(args);
	const std::string_view program = first_token(args);
	if (program.empty()) {
		terminal::write_line("usage: run <counter|clock|checksum|io|demo> [seconds]");
		return;
	}

	uint32_t runtime_seconds = 0;
	std::string_view rest = rest_after_token(args);
	if (!rest.empty()) {
		if (!parse_uint(first_token(rest), runtime_seconds) || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: run <counter|clock|checksum|io|demo> [seconds]");
			return;
		}
	}

	if (program == "demo") {
		print_spawn_result(task::spawn("counter", runtime_seconds == 0 ? 10 : runtime_seconds));
		print_spawn_result(task::spawn("clock", runtime_seconds == 0 ? 12 : runtime_seconds));
		print_spawn_result(task::spawn("checksum", runtime_seconds == 0 ? 8 : runtime_seconds));
		print_spawn_result(task::spawn("io", runtime_seconds == 0 ? 15 : runtime_seconds));
		return;
	}

	print_spawn_result(task::spawn(program, runtime_seconds));
}

void command_syscall(std::string_view args)
{
	args = trim_left(args);
	const std::string_view name = first_token(args);
	std::string_view rest = rest_after_token(args);
	if (name.empty()) {
		terminal::write_line("usage: syscall <getpid|uptime|uid|gid|login|taskcount|spawn|kill|sleep|reap|priority|setpriority>");
		return;
	}

	uint32_t result = 0;
	if (name == "getpid") {
		result = syscall::invoke(syscall::GetPid);
	} else if (name == "uptime") {
		result = syscall::invoke(syscall::Uptime);
	} else if (name == "uid") {
		result = syscall::invoke(syscall::GetUid);
	} else if (name == "gid") {
		result = syscall::invoke(syscall::GetGid);
	} else if (name == "login") {
		const std::string_view account = first_token(rest);
		if (account.empty() || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: syscall login <root|user|guest>");
			return;
		}
		result = syscall::invoke(
			syscall::Login,
			reinterpret_cast<uint32_t>(account.data()),
			static_cast<uint32_t>(account.size()));
	} else if (name == "yield") {
		result = syscall::invoke(syscall::Yield);
	} else if (name == "taskcount") {
		result = syscall::invoke(syscall::TaskCount);
	} else if (name == "reap") {
		result = syscall::invoke(syscall::Reap);
	} else if (name == "priority") {
		uint32_t pid = 0;
		if (!parse_uint(first_token(rest), pid) || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: syscall priority <pid>");
			return;
		}
		result = syscall::invoke(syscall::GetPriority, pid);
	} else if (name == "setpriority") {
		uint32_t pid = 0;
		uint32_t priority = 0;
		const std::string_view pid_text = first_token(rest);
		rest = rest_after_token(rest);
		const std::string_view priority_text = first_token(rest);
		rest = rest_after_token(rest);
		if (!parse_uint(pid_text, pid) || !parse_uint(priority_text, priority) || !rest.empty()) {
			terminal::write_line("usage: syscall setpriority <pid> <0-31>");
			return;
		}
		result = syscall::invoke(syscall::SetPriority, pid, priority);
	} else if (name == "spawn") {
		const std::string_view program = first_token(rest);
		rest = rest_after_token(rest);
		uint32_t runtime_seconds = 0;
		if (program.empty()) {
			terminal::write_line("usage: syscall spawn <counter|clock|checksum|io> [seconds]");
			return;
		}
		if (!rest.empty() && (!parse_uint(first_token(rest), runtime_seconds) || !rest_after_token(rest).empty())) {
			terminal::write_line("usage: syscall spawn <counter|clock|checksum|io> [seconds]");
			return;
		}
		result = syscall::invoke(
			syscall::Spawn,
			reinterpret_cast<uint32_t>(program.data()),
			static_cast<uint32_t>(program.size()),
			runtime_seconds);
	} else if (name == "kill") {
		uint32_t pid = 0;
		if (!parse_uint(first_token(rest), pid) || !rest_after_token(rest).empty()) {
			terminal::write_line("usage: syscall kill <pid>");
			return;
		}
		result = syscall::invoke(syscall::Kill, pid);
	} else if (name == "sleep") {
		uint32_t pid = 0;
		uint32_t seconds = 0;
		const std::string_view pid_text = first_token(rest);
		rest = rest_after_token(rest);
		const std::string_view seconds_text = first_token(rest);
		rest = rest_after_token(rest);
		if (!parse_uint(pid_text, pid) || !parse_uint(seconds_text, seconds) || !rest.empty()) {
			terminal::write_line("usage: syscall sleep <pid> <seconds>");
			return;
		}
		result = syscall::invoke(syscall::Sleep, pid, seconds);
	} else {
		terminal::write("unknown syscall command: ");
		terminal::write_line(name);
		return;
	}

	terminal::write("syscall ");
	terminal::write(name);
	terminal::write(" -> ");
	terminal::write_uint(result);
	terminal::write_line("");
}

bool parse_pid_arg(std::string_view args, uint32_t& pid)
{
	args = trim_left(args);
	if (args.empty()) {
		return false;
	}

	if (first_token(args) == "/pid") {
		args = rest_after_token(args);
	}

	return parse_uint(first_token(args), pid) && rest_after_token(args).empty();
}

void command_nice(std::string_view args)
{
	if (!security::require(security::Capability::TaskManage, "shell.nice", "task")) {
		terminal::write_line("nice denied; missing task-manage capability");
		return;
	}

	args = trim_left(args);
	uint32_t pid = 0;
	uint32_t priority = 0;
	const std::string_view pid_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view priority_text = first_token(rest);
	rest = rest_after_token(rest);

	if (!parse_uint(pid_text, pid) || !parse_uint(priority_text, priority) || !rest.empty()) {
		terminal::write_line("usage: nice <pid> <priority-0-31>");
		return;
	}

	if (!task::set_priority(pid, priority)) {
		terminal::write_line("priority change failed; pid may be missing, system, or out of range");
		return;
	}

	terminal::write("pid=");
	terminal::write_uint(pid);
	terminal::write(" priority=");
	terminal::write_uint(priority);
	terminal::write_line("");
}

void command_renice(std::string_view args)
{
	command_nice(args);
}

void command_kill(std::string_view args)
{
	if (!security::require(security::Capability::TaskManage, "shell.kill", "task")) {
		terminal::write_line("kill denied; missing task-manage capability");
		return;
	}

	uint32_t pid = 0;
	if (!parse_pid_arg(args, pid)) {
		terminal::write_line("usage: kill <pid>");
		return;
	}

	if (!task::kill(pid)) {
		terminal::write_line("kill failed; system tasks cannot be killed");
		return;
	}

	terminal::write("stopped pid=");
	terminal::write_uint(pid);
	terminal::write_line("");
}

void command_taskkill(std::string_view args)
{
	command_kill(args);
}

void command_sleep(std::string_view args)
{
	if (!security::require(security::Capability::TaskManage, "shell.sleep", "task")) {
		terminal::write_line("sleep denied; missing task-manage capability");
		return;
	}

	args = trim_left(args);
	uint32_t pid = 0;
	uint32_t seconds = 0;
	const std::string_view pid_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view seconds_text = first_token(rest);
	rest = rest_after_token(rest);
	if (!parse_uint(pid_text, pid) || !parse_uint(seconds_text, seconds) || !rest.empty()) {
		terminal::write_line("usage: sleep <pid> <seconds>");
		return;
	}

	if (!task::sleep(pid, seconds)) {
		terminal::write_line("sleep failed; task may not exist or may be a system task");
		return;
	}

	terminal::write("sleeping pid=");
	terminal::write_uint(pid);
	terminal::write(" for ");
	terminal::write_uint(seconds);
	terminal::write_line(" seconds");
}

void command_reap(std::string_view args)
{
	if (!security::require(security::Capability::TaskManage, "shell.reap", "task")) {
		terminal::write_line("reap denied; missing task-manage capability");
		return;
	}

	if (!trim_left(args).empty()) {
		terminal::write_line("usage: reap");
		return;
	}

	const uint32_t count = task::reap_stopped();
	terminal::write("reaped ");
	terminal::write_uint(count);
	terminal::write_line(" stopped tasks");
}

void command_clear(std::string_view)
{
	terminal::clear();
}

void command_about(std::string_view)
{
	terminal::write_line("QuantOS: a tiny freestanding C++ kernel.");
	terminal::write_line("Now includes users, capabilities, resource limits, ramfs, devfs, procfs, paging tools, priority kernel threads, and an int 0x80 syscall ABI.");
}

void command_uname(std::string_view)
{
	terminal::write_line("QuantOS i386 freestanding-kernel multiuser threads devfs procfs syscall");
}

void command_ver(std::string_view)
{
	const vfs::File* file = vfs::find("etc/version");
	if (file == nullptr) {
		terminal::write_line("QuantOS development build");
		return;
	}

	terminal::write(std::string_view(reinterpret_cast<const char*>(file->data), file->size));
	if (file->size == 0 || file->data[file->size - 1] != '\n') {
		terminal::write_line("");
	}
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
	terminal::write(", mode=4KiB");
	terminal::write(", mapped=");
	terminal::write_uint(paging::mapped_pages());
	terminal::write(" pages (");
	terminal::write_uint(paging::mapped_mebibytes());
	terminal::write_line(" MiB)");
	terminal::write("directory=");
	terminal::write_hex(static_cast<uint32_t>(paging::page_directory_address()));
	terminal::write_line("");
}

void command_vaddr(std::string_view args)
{
	args = trim_left(args);
	uint32_t address = 0;
	if (args.empty() || !parse_number(first_token(args), address) || !rest_after_token(args).empty()) {
		terminal::write_line("usage: vaddr <address-decimal-or-hex>");
		return;
	}

	uintptr_t physical = 0;
	terminal::write("virt ");
	terminal::write_hex(address);
	if (!paging::translate(address, physical)) {
		terminal::write_line(" is not mapped");
		return;
	}

	terminal::write(" -> phys ");
	terminal::write_hex(static_cast<uint32_t>(physical));
	terminal::write_line("");
}

void command_vmap(std::string_view args)
{
	args = trim_left(args);
	uint32_t virtual_address = 0;
	uint32_t physical_address = 0;
	const std::string_view virtual_text = first_token(args);
	std::string_view rest = rest_after_token(args);
	const std::string_view physical_text = first_token(rest);
	rest = rest_after_token(rest);

	if (!parse_number(virtual_text, virtual_address) || !parse_number(physical_text, physical_address) || !rest.empty()) {
		terminal::write_line("usage: vmap <high-virt> <phys-frame>");
		return;
	}

	const uintptr_t virtual_page = virtual_address & ~(static_cast<uintptr_t>(paging::kPageSize) - 1u);
	const uintptr_t physical_page = physical_address & ~(static_cast<uintptr_t>(paging::kPageSize) - 1u);
	if (virtual_page < kShellVirtualBase) {
		terminal::write_line("refusing to remap kernel identity area; use 0x40000000 or higher");
		return;
	}
	if (!memory::owns_frame(physical_page)) {
		terminal::write_line("physical address is outside tracked RAM");
		return;
	}

	if (!paging::map_page(virtual_page, physical_page, paging::PageWritable)) {
		terminal::write_line("map failed");
		return;
	}

	terminal::write("mapped virt ");
	terminal::write_hex(static_cast<uint32_t>(virtual_page));
	terminal::write(" -> phys ");
	terminal::write_hex(static_cast<uint32_t>(physical_page));
	terminal::write_line("");
}

void command_vunmap(std::string_view args)
{
	args = trim_left(args);
	uint32_t virtual_address = 0;
	if (args.empty() || !parse_number(first_token(args), virtual_address) || !rest_after_token(args).empty()) {
		terminal::write_line("usage: vunmap <high-virt>");
		return;
	}

	const uintptr_t virtual_page = virtual_address & ~(static_cast<uintptr_t>(paging::kPageSize) - 1u);
	if (virtual_page < kShellVirtualBase) {
		terminal::write_line("refusing to unmap kernel identity area");
		return;
	}
	if (!paging::unmap_page(virtual_page)) {
		terminal::write_line("page was not mapped");
		return;
	}

	terminal::write("unmapped virt ");
	terminal::write_hex(static_cast<uint32_t>(virtual_page));
	terminal::write_line("");
}

void command_vmaptest(std::string_view args)
{
	if (!trim_left(args).empty()) {
		terminal::write_line("usage: vmaptest");
		return;
	}

	uintptr_t virtual_page = kShellVirtualBase;
	while (virtual_page < kShellVirtualLimit && paging::is_mapped(virtual_page)) {
		virtual_page += paging::kPageSize;
	}
	if (virtual_page >= kShellVirtualLimit) {
		terminal::write_line("no free virtual test slot");
		return;
	}

	const uintptr_t frame = memory::allocate_frame();
	if (frame == 0) {
		terminal::write_line("no free physical frames");
		return;
	}

	if (!paging::map_page(virtual_page, frame, paging::PageWritable)) {
		memory::free_frame(frame);
		terminal::write_line("map failed");
		return;
	}

	constexpr uint32_t kMagic = 0x51544F53u; // "QTOS"
	auto* cell = reinterpret_cast<volatile uint32_t*>(virtual_page);
	*cell = kMagic;
	const bool ok = *cell == kMagic;

	terminal::write(ok ? "virtual memory ok: " : "virtual memory failed: ");
	terminal::write_hex(static_cast<uint32_t>(virtual_page));
	terminal::write(" -> ");
	terminal::write_hex(static_cast<uint32_t>(frame));
	terminal::write_line("");
}

void command_serial(std::string_view)
{
	if (!serial::is_ready()) {
		terminal::write_line("serial port is not ready");
		return;
	}

	serial::write("serial command from QuantOS shell\n");
	terminal::write_line("serial message written to COM1");
}

void command_echo(std::string_view args)
{
	terminal::write_line(args);
}

void command_selftest(std::string_view args)
{
	args = trim_left(args);
	const std::string_view suite = first_token(args);
	if (!rest_after_token(args).empty()) {
		terminal::write_line("usage: selftest [all|boot|vfs|devfs|log|security|limits|procfs|users|tasks|syscall]");
		return;
	}

	selftest::run(suite);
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
	line_ready = false;
	current_directory[0] = '\0';
	prompt();
}

void input(char character)
{
	if (line_ready) {
		return;
	}
	if (line_length + 1 >= kLineCapacity) {
		return;
	}

	line[line_length++] = character;
	line[line_length] = '\0';
	terminal::put(character);
}

void backspace()
{
	if (line_ready) {
		return;
	}
	if (line_length == 0) {
		return;
	}

	line[--line_length] = '\0';
	terminal::put('\b');
}

void submit()
{
	if (line_ready) {
		return;
	}
	terminal::put('\n');
	line_ready = true;
}

void poll()
{
	if (!line_ready) {
		return;
	}

	execute();
	reset_line();
	line_ready = false;
	prompt();
}
}
