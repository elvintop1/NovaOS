#include "quantos/vfs.hpp"
#include "quantos/initrd.hpp"
#include "quantos/log.hpp"
#include "quantos/memory.hpp"
#include "quantos/resource.hpp"
#include "quantos/security.hpp"
#include "quantos/task.hpp"
#include "quantos/timer.hpp"
#include "quantos/terminal.hpp"
#include "quantos/user.hpp"

#include <array>
#include <stddef.h>

namespace quantos::vfs {
namespace {
constexpr uint32_t kMaxFiles = 32;
constexpr uint32_t kMaxRamFiles = 16;
constexpr uint32_t kMaxRamDirectories = 16;
constexpr uint32_t kDeviceFileCount = 9;
constexpr uint32_t kProcFileCount = 13;
constexpr uint32_t kMaxDirectoryEntries = kMaxFiles + kMaxRamFiles + kMaxRamDirectories + kDeviceFileCount + kProcFileCount + 2;
constexpr uint32_t kMaxPathLength = 64;
constexpr uint32_t kDeviceBufferSize = 512;
constexpr uint32_t kProcBufferSize = 2048;

struct RamFile {
	bool used;
	char name[kMaxPathLength];
	uint8_t* data;
	uint32_t size;
	uint32_t capacity;
	uint16_t mode;
	uint32_t uid;
	uint32_t gid;
};

struct RamDirectory {
	bool used;
	char name[kMaxPathLength];
	uint16_t mode;
	uint32_t uid;
	uint32_t gid;
};

struct ProcFileDescriptor {
	std::string_view name;
};

struct DeviceFileDescriptor {
	std::string_view name;
	uint16_t mode;
	bool writable;
};

struct DeviceBuffer {
	std::array<uint8_t, kDeviceBufferSize> bytes;
	uint32_t size;
};

struct ProcBuffer {
	std::array<uint8_t, kProcBufferSize> bytes;
	uint32_t size;
};

constexpr std::array<DeviceFileDescriptor, kDeviceFileCount> device_files {{
	{"dev/null", 0666, true},
	{"dev/nul", 0666, true},
	{"dev/zero", 0444, false},
	{"dev/random", 0444, false},
	{"dev/uptime", 0444, false},
	{"dev/console", 0622, true},
	{"dev/tty", 0622, true},
	{"dev/kmsg", 0622, true},
	{"dev/audit", 0600, true},
}};

constexpr std::array<ProcFileDescriptor, kProcFileCount> proc_files {{
	{"proc/version"},
	{"proc/uptime"},
	{"proc/meminfo"},
	{"proc/tasks"},
	{"proc/sched"},
	{"proc/mounts"},
	{"proc/filesystems"},
	{"proc/users"},
	{"proc/kmsg"},
	{"proc/logstats"},
	{"proc/security"},
	{"proc/audit"},
	{"proc/limits"},
}};

std::array<File, kMaxFiles> files {};
std::array<RamFile, kMaxRamFiles> ram_files {};
std::array<RamDirectory, kMaxRamDirectories> ram_directories {};
std::array<File, kMaxRamFiles> ram_file_views {};
File device_file_view {};
File proc_file_view {};
DeviceBuffer device_buffer {};
ProcBuffer proc_buffer {};
uint32_t files_count = 0;
uint32_t ram_files_count = 0;
uint32_t ram_directories_count = 0;
uint32_t random_state = 0x51544F53u;
bool mounted = false;
std::string_view source = "none";

uint32_t ram_file_count_for_uid(uint32_t uid);
uint32_t ram_directory_count_for_uid(uint32_t uid);
uint32_t ram_bytes_for_uid(uint32_t uid);

std::string_view normalize_path(std::string_view path)
{
	while (path.size() >= 2 && path[0] == '.' && path[1] == '/') {
		path.remove_prefix(2);
	}

	while (!path.empty() && path[0] == '/') {
		path.remove_prefix(1);
	}

	if (path == ".") {
		return {};
	}

	return path;
}

std::string_view normalize_directory_path(std::string_view path)
{
	path = normalize_path(path);
	while (!path.empty() && path[path.size() - 1] == '/') {
		path.remove_suffix(1);
	}
	return path;
}

bool starts_with(std::string_view text, std::string_view prefix)
{
	return text.size() >= prefix.size() && text.substr(0, prefix.size()) == prefix;
}

bool is_proc_path(std::string_view path)
{
	path = normalize_path(path);
	return path == "proc" || starts_with(path, "proc/");
}

bool is_device_path(std::string_view path)
{
	path = normalize_path(path);
	return path == "dev" || starts_with(path, "dev/");
}

bool is_descendant_of(std::string_view file_name, std::string_view directory)
{
	if (directory.empty()) {
		return !file_name.empty();
	}

	return file_name.size() > directory.size()
		&& starts_with(file_name, directory)
		&& file_name[directory.size()] == '/';
}

std::string_view child_path(std::string_view file_name, std::string_view directory)
{
	if (directory.empty()) {
		return file_name;
	}

	return file_name.substr(directory.size() + 1);
}

size_t find_separator(std::string_view text)
{
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == '/') {
			return i;
		}
	}
	return text.size();
}

std::string_view parent_directory(std::string_view path)
{
	path = normalize_path(path);
	for (size_t i = path.size(); i > 0; --i) {
		if (path[i - 1] == '/') {
			return path.substr(0, i - 1);
		}
	}
	return {};
}

size_t bounded_length(const char* text, size_t max_length)
{
	size_t length = 0;
	while (length < max_length && text[length] != '\0') {
		++length;
	}
	return length;
}

std::string_view ram_name(const RamFile& file)
{
	return {file.name, bounded_length(file.name, sizeof(file.name))};
}

std::string_view ram_directory_name(const RamDirectory& directory)
{
	return {directory.name, bounded_length(directory.name, sizeof(directory.name))};
}

uint16_t permission_bits(uint16_t mode, uint32_t owner_uid, uint32_t owner_gid)
{
	if (user::is_root()) {
		return 07u;
	}
	if (user::uid() == owner_uid) {
		return static_cast<uint16_t>((mode >> 6) & 07u);
	}
	if (user::gid() == owner_gid) {
		return static_cast<uint16_t>((mode >> 3) & 07u);
	}
	return static_cast<uint16_t>(mode & 07u);
}

bool can_read(uint16_t mode, uint32_t uid, uint32_t gid)
{
	return (permission_bits(mode, uid, gid) & 04u) != 0;
}

bool can_write(uint16_t mode, uint32_t uid, uint32_t gid)
{
	return (permission_bits(mode, uid, gid) & 02u) != 0;
}

bool can_execute(uint16_t mode, uint32_t uid, uint32_t gid)
{
	return (permission_bits(mode, uid, gid) & 01u) != 0;
}

bool owns_node(uint32_t uid)
{
	return user::is_root() || user::uid() == uid;
}

const DeviceFileDescriptor* find_device_file(std::string_view path)
{
	path = normalize_path(path);
	for (const auto& file : device_files) {
		if (file.name == path) {
			return &file;
		}
	}
	return nullptr;
}

const ProcFileDescriptor* find_proc_file(std::string_view path)
{
	path = normalize_path(path);
	for (const auto& file : proc_files) {
		if (file.name == path) {
			return &file;
		}
	}
	return nullptr;
}

void device_append(std::string_view text)
{
	for (char character : text) {
		if (device_buffer.size >= device_buffer.bytes.size()) {
			return;
		}
		device_buffer.bytes[device_buffer.size++] = static_cast<uint8_t>(character);
	}
}

void device_append_char(char character)
{
	if (device_buffer.size < device_buffer.bytes.size()) {
		device_buffer.bytes[device_buffer.size++] = static_cast<uint8_t>(character);
	}
}

void device_append_uint(uint32_t value)
{
	char digits[10];
	uint32_t length = 0;
	do {
		digits[length++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value != 0 && length < sizeof(digits));

	while (length > 0) {
		device_append_char(digits[--length]);
	}
}

void device_append_hex_byte(uint8_t value)
{
	constexpr char digits[] = "0123456789abcdef";
	device_append_char(digits[(value >> 4) & 0xFu]);
	device_append_char(digits[value & 0xFu]);
}

uint32_t next_random()
{
	random_state = random_state * 1664525u + 1013904223u + timer::ticks();
	return random_state;
}

void build_device_file(std::string_view name)
{
	device_buffer.size = 0;
	if (name == "dev/zero") {
		for (uint32_t i = 0; i < 64 && device_buffer.size < device_buffer.bytes.size(); ++i) {
			device_buffer.bytes[device_buffer.size++] = 0;
		}
	} else if (name == "dev/random") {
		for (uint32_t i = 0; i < 16; ++i) {
			const uint32_t value = next_random();
			device_append_hex_byte(static_cast<uint8_t>(value >> 24));
			device_append_hex_byte(static_cast<uint8_t>(value >> 16));
			device_append_hex_byte(static_cast<uint8_t>(value >> 8));
			device_append_hex_byte(static_cast<uint8_t>(value));
			if (i != 15) {
				device_append_char(' ');
			}
		}
		device_append_char('\n');
	} else if (name == "dev/uptime") {
		device_append_uint(timer::uptime_seconds());
		device_append(" seconds\n");
	} else if (name == "dev/kmsg") {
		device_buffer.size = log::copy_to(device_buffer.bytes.data(), device_buffer.bytes.size());
	} else if (name == "dev/audit") {
		device_append("allowed=");
		device_append_uint(security::allow_count());
		device_append(" denied=");
		device_append_uint(security::deny_count());
		device_append(" last=");
		device_append(security::last_decision());
		device_append(" action=");
		device_append(security::last_action());
		device_append(" target=");
		device_append(security::last_target());
		device_append("\n");
	} else if (name == "dev/console" || name == "dev/tty") {
		device_append("QuantOS VGA console\n");
	}
}

bool write_device(std::string_view path, std::string_view contents)
{
	path = normalize_path(path);
	const DeviceFileDescriptor* device = find_device_file(path);
	if (device == nullptr || !device->writable || !can_write(device->mode, 0, 0)) {
		return false;
	}

	if (path == "dev/null" || path == "dev/nul") {
		return true;
	}
	if (path == "dev/console" || path == "dev/tty") {
		if (!security::require(security::Capability::DeviceWrite, "dev.write", path)) {
			return false;
		}
		terminal::write(contents);
		if (contents.empty() || contents[contents.size() - 1] != '\n') {
			terminal::write_line("");
		}
		return true;
	}
	if (path == "dev/kmsg") {
		if (!security::require(security::Capability::LogWrite, "log.write", path)) {
			return false;
		}
		log::info(contents);
		return true;
	}
	if (path == "dev/audit") {
		return security::require(security::Capability::SystemAdmin, "audit.write", contents);
	}
	return false;
}

void proc_append(std::string_view text)
{
	for (char character : text) {
		if (proc_buffer.size >= proc_buffer.bytes.size()) {
			return;
		}
		proc_buffer.bytes[proc_buffer.size++] = static_cast<uint8_t>(character);
	}
}

void proc_append_char(char character)
{
	if (proc_buffer.size < proc_buffer.bytes.size()) {
		proc_buffer.bytes[proc_buffer.size++] = static_cast<uint8_t>(character);
	}
}

void proc_append_uint(uint32_t value)
{
	char digits[10];
	uint32_t length = 0;
	do {
		digits[length++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value != 0 && length < sizeof(digits));

	while (length > 0) {
		proc_append_char(digits[--length]);
	}
}

void proc_append_hex(uint32_t value)
{
	proc_append("0x");
	for (int shift = 28; shift >= 0; shift -= 4) {
		const uint32_t nibble = (value >> shift) & 0xFu;
		proc_append_char(static_cast<char>(nibble < 10 ? '0' + nibble : 'a' + (nibble - 10)));
	}
}

void proc_append_line(std::string_view key, std::string_view value)
{
	proc_append(key);
	proc_append(": ");
	proc_append(value);
	proc_append("\n");
}

void proc_append_line_uint(std::string_view key, uint32_t value, std::string_view suffix = {})
{
	proc_append(key);
	proc_append(": ");
	proc_append_uint(value);
	proc_append(suffix);
	proc_append("\n");
}

void proc_append_task_row(const task::Task& item)
{
	proc_append_uint(item.pid);
	proc_append("\t");
	proc_append_uint(item.uid);
	proc_append("\t");
	proc_append(task::state_name(item.state));
	proc_append("\t");
	proc_append(task::program_name(item.program));
	proc_append("\t");
	proc_append_uint(item.priority);
	proc_append("\t");
	proc_append_uint(item.cpu_ticks);
	proc_append("\t");
	proc_append_uint(item.work_units);
	proc_append("\t");
	proc_append_uint(item.events);
	proc_append("\t");
	proc_append(std::string_view(item.name, bounded_length(item.name, sizeof(item.name))));
	proc_append("\n");
}

void build_proc_version()
{
	proc_append_line("name", "QuantOS");
	proc_append_line("kernel", "i386 freestanding C++ kernel");
	proc_append_line("stage", "resource-governance-devfs-procfs-security");
	proc_append_line("abi", "int 0x80");
	proc_append_line("scheduler", "cooperative priority kernel threads");
	proc_append_line("user", user::current().name);
}

void build_proc_uptime()
{
	proc_append_uint(timer::uptime_seconds());
	proc_append(" seconds\n");
	proc_append_uint(timer::ticks());
	proc_append(" ticks\n");
}

void build_proc_meminfo()
{
	const auto& mem = memory::info();
	proc_append_line_uint("MemTotalKiB", mem.total_kib);
	proc_append_line_uint("LowerKiB", mem.lower_kib);
	proc_append_line_uint("UpperKiB", mem.upper_kib);
	proc_append_line_uint("FramesTotal", mem.total_frames);
	proc_append_line_uint("FramesUsed", mem.used_frames);
	proc_append_line_uint("FramesFree", mem.free_frames);
	proc_append("HeapStart: ");
	proc_append_hex(static_cast<uint32_t>(mem.heap_start));
	proc_append("\nHeapEnd: ");
	proc_append_hex(static_cast<uint32_t>(mem.heap_end));
	proc_append("\n");
	proc_append_line_uint("HeapUsed", mem.heap_used, " bytes");
	proc_append_line_uint("HeapFree", mem.heap_free, " bytes");
	proc_append_line_uint("HeapLargestFree", mem.heap_largest_free, " bytes");
	proc_append_line_uint("HeapAllocations", mem.heap_allocations);
}

void build_proc_tasks()
{
	proc_append("pid\tuid\tstate\tprogram\tprio\tcpu\twork\tevents\tname\n");
	for (uint32_t i = 0; i < task::max_tasks(); ++i) {
		const task::Task* item = task::task_at(i);
		if (item != nullptr) {
			proc_append_task_row(*item);
		}
	}
}

void build_proc_sched()
{
	proc_append_line("mode", "cooperative-priority");
	proc_append_line_uint("current_pid", task::current_pid());
	proc_append_line_uint("tasks", task::task_count());
	proc_append_line_uint("max_tasks", task::max_tasks());
	proc_append_line_uint("runnable", task::runnable_count());
	proc_append_line_uint("context_switches", task::context_switches());
	proc_append_line_uint("hz", task::timer_frequency());
	proc_append_line_uint("default_priority", task::kDefaultPriority);
	proc_append_line_uint("max_priority", task::kMaxPriority);
}

void build_proc_mounts()
{
	proc_append("/ ");
	proc_append(source);
	proc_append(" rw\n");
	proc_append("/dev devfs rw\n");
	proc_append("/proc procfs ro\n");
}

void build_proc_filesystems()
{
	proc_append("initrd\n");
	proc_append("ramfs\n");
	proc_append("devfs\n");
	proc_append("procfs\n");
	proc_append("kmsg\n");
	proc_append("securityfs\n");
	proc_append("resourcefs\n");
}

void build_proc_users()
{
	proc_append("name\tuid\tgid\thome\tadmin\tcurrent\n");
	for (uint32_t i = 0; i < user::account_count(); ++i) {
		const user::Account* account = user::account_at(i);
		if (account == nullptr) {
			continue;
		}
		proc_append(account->name);
		proc_append("\t");
		proc_append_uint(account->uid);
		proc_append("\t");
		proc_append_uint(account->gid);
		proc_append("\t/");
		proc_append(account->home);
		proc_append("\t");
		proc_append(account->administrator ? "yes" : "no");
		proc_append("\t");
		proc_append(account->uid == user::uid() ? "*" : "");
		proc_append("\n");
	}
}

void build_proc_kmsg()
{
	proc_buffer.size = log::copy_to(proc_buffer.bytes.data(), proc_buffer.bytes.size());
}

void build_proc_logstats()
{
	proc_append_line_uint("entries", log::entry_count());
	proc_append_line_uint("dropped_bytes", log::dropped_bytes());
}

void proc_append_capability_list(uint32_t mask)
{
	uint32_t count = 0;
	for (uint32_t i = 0; i < security::capability_count(); ++i) {
		const security::Capability capability = security::capability_at(i);
		if ((mask & static_cast<uint32_t>(capability)) == 0) {
			continue;
		}
		if (count != 0) {
			proc_append(",");
		}
		proc_append(security::name(capability));
		++count;
	}
	if (count == 0) {
		proc_append("(none)");
	}
}

void build_proc_security()
{
	proc_append("user: ");
	proc_append(user::current().name);
	proc_append("\nbase: ");
	proc_append_capability_list(security::base_mask());
	proc_append("\neffective: ");
	proc_append_capability_list(security::current_mask());
	proc_append("\nmodel: capability+unix-mode-bits\n");
}

void build_proc_audit()
{
	proc_append_line_uint("allowed", security::allow_count());
	proc_append_line_uint("denied", security::deny_count());
	proc_append_line("last", security::last_decision());
	proc_append_line("last_action", security::last_action());
	proc_append_line("last_target", security::last_target());
}

void proc_append_limit_value(uint32_t value)
{
	if (value == 0xFFFFFFFFu) {
		proc_append("unlimited");
		return;
	}
	proc_append_uint(value);
}

void proc_append_limit_line(std::string_view name, uint32_t used, uint32_t limit)
{
	proc_append(name);
	proc_append(": ");
	proc_append_uint(used);
	proc_append("/");
	proc_append_limit_value(limit);
	proc_append("\n");
}

void build_proc_limits()
{
	const uint32_t uid = user::uid();
	const resource::Limits limits = resource::limits_for_uid(uid);
	proc_append("user: ");
	proc_append(user::current().name);
	proc_append("\nuid: ");
	proc_append_uint(uid);
	proc_append("\n");
	proc_append_limit_line("ram_files", ram_file_count_for_uid(uid), limits.ram_files);
	proc_append_limit_line("ram_dirs", ram_directory_count_for_uid(uid), limits.ram_directories);
	proc_append_limit_line("ram_bytes", ram_bytes_for_uid(uid), limits.ram_bytes);
	proc_append_limit_line("tasks", task::task_count_for_uid(uid), limits.tasks);
	proc_append_line_uint("resource_allowed", resource::allow_count());
	proc_append_line_uint("resource_denied", resource::deny_count());
	proc_append_line("last", resource::last_decision());
	proc_append_line("last_action", resource::last_action());
	proc_append_line("last_target", resource::last_target());
}

void build_proc_file(std::string_view name)
{
	proc_buffer.size = 0;
	if (name == "proc/version") {
		build_proc_version();
	} else if (name == "proc/uptime") {
		build_proc_uptime();
	} else if (name == "proc/meminfo") {
		build_proc_meminfo();
	} else if (name == "proc/tasks") {
		build_proc_tasks();
	} else if (name == "proc/sched") {
		build_proc_sched();
	} else if (name == "proc/mounts") {
		build_proc_mounts();
	} else if (name == "proc/filesystems") {
		build_proc_filesystems();
	} else if (name == "proc/users") {
		build_proc_users();
	} else if (name == "proc/kmsg") {
		build_proc_kmsg();
	} else if (name == "proc/logstats") {
		build_proc_logstats();
	} else if (name == "proc/security") {
		build_proc_security();
	} else if (name == "proc/audit") {
		build_proc_audit();
	} else if (name == "proc/limits") {
		build_proc_limits();
	}
}

void refresh_mount_source()
{
	mounted = true;
	if (files_count > 0) {
		source = ram_files_count > 0 || ram_directories_count > 0 ? "initrd+ramfs+devfs+procfs" : "initrd+devfs+procfs";
		return;
	}

	source = ram_files_count > 0 || ram_directories_count > 0 ? "ramfs+devfs+procfs" : "devfs+procfs";
}

bool copy_name(RamFile& file, std::string_view path)
{
	path = normalize_path(path);
	if (path.empty() || path.size() >= kMaxPathLength) {
		return false;
	}
	if (path[path.size() - 1] == '/') {
		return false;
	}

	for (size_t i = 0; i < path.size(); ++i) {
		file.name[i] = path[i];
	}
	file.name[path.size()] = '\0';
	return true;
}

bool copy_name(RamDirectory& directory, std::string_view path)
{
	path = normalize_directory_path(path);
	if (path.empty() || path.size() >= kMaxPathLength) {
		return false;
	}

	for (size_t i = 0; i < path.size(); ++i) {
		directory.name[i] = path[i];
	}
	directory.name[path.size()] = '\0';
	return true;
}

RamFile* find_ram_file(std::string_view path)
{
	path = normalize_path(path);
	for (auto& file : ram_files) {
		if (file.used && ram_name(file) == path) {
			return &file;
		}
	}
	return nullptr;
}

RamDirectory* find_ram_directory(std::string_view path)
{
	path = normalize_directory_path(path);
	for (auto& directory : ram_directories) {
		if (directory.used && ram_directory_name(directory) == path) {
			return &directory;
		}
	}
	return nullptr;
}

bool directory_metadata(std::string_view path, uint16_t& mode, uint32_t& uid, uint32_t& gid)
{
	path = normalize_directory_path(path);
	if (path.empty() || path == "dev" || path == "proc") {
		mode = kDefaultDirectoryMode;
		uid = 0;
		gid = 0;
		return true;
	}

	RamDirectory* ram_directory = find_ram_directory(path);
	if (ram_directory != nullptr) {
		mode = ram_directory->mode;
		uid = ram_directory->uid;
		gid = ram_directory->gid;
		return true;
	}

	if (directory_exists(path)) {
		mode = kDefaultDirectoryMode;
		uid = 0;
		gid = 0;
		return true;
	}

	return false;
}

bool can_read_directory(std::string_view path)
{
	uint16_t mode = 0;
	uint32_t uid = 0;
	uint32_t gid = 0;
	return directory_metadata(path, mode, uid, gid) && can_read(mode, uid, gid) && can_execute(mode, uid, gid);
}

bool can_write_directory(std::string_view path)
{
	path = normalize_directory_path(path);
	if (is_device_path(path) || is_proc_path(path)) {
		return false;
	}

	uint16_t mode = 0;
	uint32_t uid = 0;
	uint32_t gid = 0;
	if (!directory_metadata(path, mode, uid, gid)) {
		return false;
	}
	return can_write(mode, uid, gid) && can_execute(mode, uid, gid);
}

RamFile* free_ram_slot()
{
	for (auto& file : ram_files) {
		if (!file.used) {
			return &file;
		}
	}
	return nullptr;
}

RamDirectory* free_ram_directory_slot()
{
	for (auto& directory : ram_directories) {
		if (!directory.used) {
			return &directory;
		}
	}
	return nullptr;
}

bool seed_directory(std::string_view path, uint32_t uid, uint32_t gid, uint16_t mode)
{
	RamDirectory* directory = free_ram_directory_slot();
	if (directory == nullptr || !copy_name(*directory, path)) {
		return false;
	}

	directory->used = true;
	directory->uid = uid;
	directory->gid = gid;
	directory->mode = mode;
	return true;
}

File make_file_view(const RamFile& file)
{
	return File {
		ram_name(file),
		file.data,
		file.size,
		file.mode,
		file.uid,
		file.gid,
		true,
	};
}

void refresh_ram_file_views()
{
	ram_files_count = 0;
	for (const auto& file : ram_files) {
		if (!file.used) {
			continue;
		}

		if (ram_files_count < ram_file_views.size()) {
			ram_file_views[ram_files_count++] = make_file_view(file);
		}
	}
}

void refresh_ram_directory_count()
{
	ram_directories_count = 0;
	for (const auto& directory : ram_directories) {
		if (directory.used) {
			++ram_directories_count;
		}
	}
}

uint32_t ram_file_count_for_uid(uint32_t uid)
{
	uint32_t count = 0;
	for (const auto& file : ram_files) {
		if (file.used && file.uid == uid) {
			++count;
		}
	}
	return count;
}

uint32_t ram_directory_count_for_uid(uint32_t uid)
{
	uint32_t count = 0;
	for (const auto& directory : ram_directories) {
		if (directory.used && directory.uid == uid) {
			++count;
		}
	}
	return count;
}

uint32_t ram_bytes_for_uid(uint32_t uid)
{
	uint32_t bytes = 0;
	for (const auto& file : ram_files) {
		if (file.used && file.uid == uid) {
			bytes += file.size;
		}
	}
	return bytes;
}

uint32_t proposed_ram_bytes_for_file(const RamFile& target, uint32_t next_size)
{
	uint32_t bytes = 0;
	for (const auto& file : ram_files) {
		if (!file.used || file.uid != target.uid) {
			continue;
		}
		bytes += (&file == &target) ? next_size : file.size;
	}
	return bytes;
}

bool reserve_ram_capacity(RamFile& file, uint32_t capacity)
{
	if (capacity <= file.capacity) {
		return true;
	}

	uint32_t next_capacity = file.capacity == 0 ? 64 : file.capacity;
	while (next_capacity < capacity) {
		next_capacity *= 2;
	}

	void* next = memory::reallocate(file.data, next_capacity, 16);
	if (next == nullptr) {
		return false;
	}

	file.data = static_cast<uint8_t*>(next);
	file.capacity = next_capacity;
	return true;
}

bool write_bytes(RamFile& file, std::string_view contents, bool append)
{
	const uint32_t old_size = append ? file.size : 0;
	const uint32_t next_size = old_size + static_cast<uint32_t>(contents.size());
	if (next_size < old_size) {
		return false;
	}

	if (!resource::allow(resource::Kind::RamBytes, file.uid, proposed_ram_bytes_for_file(file, next_size), "ram.bytes", ram_name(file))) {
		return false;
	}

	if (!reserve_ram_capacity(file, next_size == 0 ? 1 : next_size)) {
		return false;
	}

	for (size_t i = 0; i < contents.size(); ++i) {
		file.data[old_size + i] = static_cast<uint8_t>(contents[i]);
	}
	file.size = next_size;
	refresh_ram_file_views();
	return true;
}

bool emit_directory_child(
	std::string_view path,
	NodeKind leaf_kind,
	uint32_t leaf_size,
	uint16_t leaf_mode,
	uint32_t leaf_uid,
	uint32_t leaf_gid,
	bool leaf_writable,
	std::string_view directory,
	std::array<std::string_view, kMaxDirectoryEntries>& emitted,
	uint32_t& emitted_count,
	DirectoryVisitor visitor,
	void* context)
{
	if (!is_descendant_of(path, directory)) {
		return true;
	}

	const std::string_view child = child_path(path, directory);
	const size_t separator = find_separator(child);
	const std::string_view name = child.substr(0, separator);
	if (name.empty()) {
		return true;
	}

	for (uint32_t j = 0; j < emitted_count; ++j) {
		if (emitted[j] == name) {
			return true;
		}
	}

	if (emitted_count < emitted.size()) {
		emitted[emitted_count++] = name;
	}

	const bool direct_child = separator == child.size();
	const NodeKind kind = direct_child ? leaf_kind : NodeKind::Directory;
	const uint32_t size = kind == NodeKind::File ? leaf_size : 0;
	const uint16_t mode = direct_child ? leaf_mode : kDefaultDirectoryMode;
	const uint32_t uid = direct_child ? leaf_uid : 0;
	const uint32_t gid = direct_child ? leaf_gid : 0;
	const bool writable = direct_child ? leaf_writable : false;
	return visitor(DirectoryEntry {name, kind, size, mode, uid, gid, writable}, context);
}
}

void initialize()
{
	files_count = 0;
	ram_files_count = 0;
	ram_directories_count = 0;
	mounted = false;
	source = "none";

	for (auto& file : ram_files) {
		file = {};
	}

	for (auto& directory : ram_directories) {
		directory = {};
	}

	seed_directory("home", 0, 0, kDefaultDirectoryMode);
	seed_directory("home/user", 1000, 1000, kDefaultDirectoryMode);
	seed_directory("tmp", 0, 0, 0777);
	seed_directory("tmp/guest", 65534, 65534, 0777);

	if (!initrd::is_available()) {
		refresh_ram_directory_count();
		refresh_mount_source();
		return;
	}

	for (uint32_t i = 0; i < initrd::file_count() && files_count < files.size(); ++i) {
		const initrd::File* file = initrd::file_at(i);
		if (file == nullptr) {
			continue;
		}

		files[files_count++] = File {
			file->name,
			file->data,
			file->size,
			0444,
			0,
			0,
			false,
		};
	}

	refresh_ram_file_views();
	refresh_ram_directory_count();
	refresh_mount_source();
}

bool is_mounted()
{
	return mounted;
}

std::string_view root_source()
{
	return source;
}

uint32_t file_count()
{
	return files_count + ram_files_count + kDeviceFileCount + kProcFileCount;
}

uint32_t ram_file_count()
{
	return ram_files_count;
}

uint32_t ram_directory_count()
{
	return ram_directories_count;
}

uint32_t ram_bytes()
{
	uint32_t bytes = 0;
	for (const auto& file : ram_files) {
		if (file.used) {
			bytes += file.size;
		}
	}
	return bytes;
}

const File* file_at(uint32_t index)
{
	if (index < ram_files_count) {
		return &ram_file_views[index];
	}

	index -= ram_files_count;
	if (index < files_count) {
		return &files[index];
	}
	index -= files_count;
	if (index < device_files.size()) {
		const auto& device_file = device_files[index];
		build_device_file(device_file.name);
		device_file_view = File {
			device_file.name,
			device_buffer.bytes.data(),
			device_buffer.size,
			device_file.mode,
			0,
			0,
			device_file.writable,
		};
		return &device_file_view;
	}
	index -= device_files.size();
	if (index < proc_files.size()) {
		const auto& proc_file = proc_files[index];
		build_proc_file(proc_file.name);
		proc_file_view = File {
			proc_file.name,
			proc_buffer.bytes.data(),
			proc_buffer.size,
			0444,
			0,
			0,
			false,
		};
		return &proc_file_view;
	}
	return nullptr;
}

const File* find(std::string_view path)
{
	path = normalize_path(path);

	const DeviceFileDescriptor* device_file = find_device_file(path);
	if (device_file != nullptr) {
		if (!can_read(device_file->mode, 0, 0)) {
			return nullptr;
		}
		build_device_file(device_file->name);
		device_file_view = File {
			device_file->name,
			device_buffer.bytes.data(),
			device_buffer.size,
			device_file->mode,
			0,
			0,
			device_file->writable,
		};
		return &device_file_view;
	}

	const ProcFileDescriptor* proc_file = find_proc_file(path);
	if (proc_file != nullptr) {
		if (!can_read(0444, 0, 0)) {
			return nullptr;
		}
		build_proc_file(proc_file->name);
		proc_file_view = File {
			proc_file->name,
			proc_buffer.bytes.data(),
			proc_buffer.size,
			0444,
			0,
			0,
			false,
		};
		return &proc_file_view;
	}

	RamFile* ram_file = find_ram_file(path);
	if (ram_file != nullptr) {
		if (!can_read(ram_file->mode, ram_file->uid, ram_file->gid)) {
			return nullptr;
		}
		refresh_ram_file_views();
		for (uint32_t i = 0; i < ram_files_count; ++i) {
			if (ram_file_views[i].name == path) {
				return &ram_file_views[i];
			}
		}
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (files[i].name == path) {
			if (!can_read(files[i].mode, files[i].uid, files[i].gid)) {
				return nullptr;
			}
			return &files[i];
		}
	}
	return nullptr;
}

bool write_file(std::string_view path, std::string_view contents)
{
	path = normalize_path(path);
	if (path.empty() || path[path.size() - 1] == '/') {
		return false;
	}
	if (is_device_path(path)) {
		return write_device(path, contents);
	}
	if (is_proc_path(path)) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.write", path)) {
		return false;
	}

	RamFile* file = find_ram_file(path);
	bool created = false;
	if (file == nullptr) {
		if (directory_exists(path)) {
			return false;
		}
		if (!can_write_directory(parent_directory(path))) {
			return false;
		}

		const uint32_t owner_uid = user::uid();
		if (!resource::allow(resource::Kind::RamFiles, owner_uid, ram_file_count_for_uid(owner_uid) + 1, "ram.file", path)) {
			return false;
		}

		file = free_ram_slot();
		if (file == nullptr || !copy_name(*file, path)) {
			return false;
		}

		file->used = true;
		file->data = nullptr;
		file->size = 0;
		file->capacity = 0;
		file->mode = kDefaultFileMode;
		file->uid = owner_uid;
		file->gid = user::gid();
		created = true;
	} else if (!can_write(file->mode, file->uid, file->gid)) {
		return false;
	}

	const bool ok = write_bytes(*file, contents, false);
	if (ok) {
		refresh_mount_source();
	} else if (created) {
		*file = {};
		refresh_ram_file_views();
		refresh_mount_source();
	}
	return ok;
}

bool append_file(std::string_view path, std::string_view contents)
{
	path = normalize_path(path);
	if (is_device_path(path)) {
		return write_device(path, contents);
	}
	RamFile* file = find_ram_file(path);
	if (file == nullptr) {
		return write_file(path, contents);
	}
	if (!security::require(security::Capability::FileWrite, "vfs.append", path)) {
		return false;
	}
	if (!can_write(file->mode, file->uid, file->gid)) {
		return false;
	}

	const bool ok = write_bytes(*file, contents, true);
	if (ok) {
		refresh_mount_source();
	}
	return ok;
}

bool copy_file(std::string_view source_path, std::string_view destination)
{
	const File* file = find(source_path);
	if (file == nullptr) {
		return false;
	}

	return write_file(destination, std::string_view(reinterpret_cast<const char*>(file->data), file->size));
}

bool rename_file(std::string_view source_path, std::string_view destination)
{
	source_path = normalize_path(source_path);
	destination = normalize_path(destination);
	if (source_path.empty() || destination.empty() || destination[destination.size() - 1] == '/') {
		return false;
	}
	if (is_device_path(source_path) || is_device_path(destination) || is_proc_path(source_path) || is_proc_path(destination)) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.rename", source_path)) {
		return false;
	}

	RamFile* file = find_ram_file(source_path);
	if (file == nullptr) {
		return false;
	}
	if (source_path == destination) {
		return true;
	}
	if (!owns_node(file->uid) || !can_write_directory(parent_directory(source_path)) || !can_write_directory(parent_directory(destination))) {
		return false;
	}
	if (find(destination) != nullptr || directory_exists(destination)) {
		return false;
	}
	if (!copy_name(*file, destination)) {
		return false;
	}

	refresh_ram_file_views();
	refresh_mount_source();
	return true;
}

bool remove_file(std::string_view path)
{
	RamFile* file = find_ram_file(path);
	if (file == nullptr) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.remove", path)) {
		return false;
	}
	if (!owns_node(file->uid) || !can_write_directory(parent_directory(path))) {
		return false;
	}

	memory::deallocate(file->data);
	*file = {};
	refresh_ram_file_views();
	refresh_mount_source();
	return true;
}

bool create_directory(std::string_view path)
{
	path = normalize_directory_path(path);
	if (path.empty() || path.size() >= kMaxPathLength) {
		return false;
	}
	if (is_device_path(path) || is_proc_path(path)) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.mkdir", path)) {
		return false;
	}
	if (find(path) != nullptr || directory_exists(path)) {
		return false;
	}
	if (!can_write_directory(parent_directory(path))) {
		return false;
	}

	const uint32_t owner_uid = user::uid();
	if (!resource::allow(resource::Kind::RamDirectories, owner_uid, ram_directory_count_for_uid(owner_uid) + 1, "ram.dir", path)) {
		return false;
	}

	RamDirectory* directory = free_ram_directory_slot();
	if (directory == nullptr || !copy_name(*directory, path)) {
		return false;
	}

	directory->used = true;
	directory->uid = owner_uid;
	directory->gid = user::gid();
	directory->mode = kDefaultDirectoryMode;
	refresh_ram_directory_count();
	refresh_mount_source();
	return true;
}

bool remove_directory(std::string_view path)
{
	path = normalize_directory_path(path);
	if (path.empty()) {
		return false;
	}

	RamDirectory* directory = find_ram_directory(path);
	if (directory == nullptr) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.rmdir", path)) {
		return false;
	}
	if (!owns_node(directory->uid) || !can_write_directory(parent_directory(path))) {
		return false;
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (is_descendant_of(files[i].name, path)) {
			return false;
		}
	}

	for (const auto& file : ram_files) {
		if (file.used && is_descendant_of(ram_name(file), path)) {
			return false;
		}
	}

	for (const auto& other : ram_directories) {
		if (other.used && &other != directory && is_descendant_of(ram_directory_name(other), path)) {
			return false;
		}
	}

	*directory = {};
	refresh_ram_directory_count();
	refresh_mount_source();
	return true;
}

bool chmod(std::string_view path, uint16_t mode)
{
	path = normalize_path(path);
	if (path.empty() || is_device_path(path) || is_proc_path(path)) {
		return false;
	}
	if (!security::require(security::Capability::FileWrite, "vfs.chmod", path)) {
		return false;
	}

	mode &= 07777;
	RamFile* file = find_ram_file(path);
	if (file != nullptr) {
		if (!owns_node(file->uid)) {
			return false;
		}
		file->mode = mode;
		refresh_ram_file_views();
		return true;
	}

	RamDirectory* directory = find_ram_directory(path);
	if (directory != nullptr) {
		if (!owns_node(directory->uid)) {
			return false;
		}
		directory->mode = mode;
		return true;
	}

	return false;
}

bool chown(std::string_view path, uint32_t uid, uint32_t gid)
{
	path = normalize_path(path);
	if (path.empty() || is_device_path(path) || is_proc_path(path) || !user::is_root()) {
		return false;
	}
	if (!security::require(security::Capability::SystemAdmin, "vfs.chown", path)) {
		return false;
	}

	RamFile* file = find_ram_file(path);
	if (file != nullptr) {
		if (file->uid != uid) {
			if (!resource::allow(resource::Kind::RamFiles, uid, ram_file_count_for_uid(uid) + 1, "ram.chown.file", path)) {
				return false;
			}
			if (!resource::allow(resource::Kind::RamBytes, uid, ram_bytes_for_uid(uid) + file->size, "ram.chown.bytes", path)) {
				return false;
			}
		}
		file->uid = uid;
		file->gid = gid;
		refresh_ram_file_views();
		return true;
	}

	RamDirectory* directory = find_ram_directory(path);
	if (directory != nullptr) {
		if (directory->uid != uid
			&& !resource::allow(resource::Kind::RamDirectories, uid, ram_directory_count_for_uid(uid) + 1, "ram.chown.dir", path)) {
			return false;
		}
		directory->uid = uid;
		directory->gid = gid;
		return true;
	}

	return false;
}

bool metadata(std::string_view path, Metadata& output)
{
	path = normalize_path(path);
	const DeviceFileDescriptor* device_file = find_device_file(path);
	if (device_file != nullptr) {
		build_device_file(device_file->name);
		output = Metadata {NodeKind::File, device_buffer.size, device_file->mode, 0, 0, device_file->writable};
		return true;
	}

	const ProcFileDescriptor* proc_file = find_proc_file(path);
	if (proc_file != nullptr) {
		build_proc_file(proc_file->name);
		output = Metadata {NodeKind::File, proc_buffer.size, 0444, 0, 0, false};
		return true;
	}

	RamFile* file = find_ram_file(path);
	if (file != nullptr) {
		output = Metadata {NodeKind::File, file->size, file->mode, file->uid, file->gid, true};
		return true;
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (files[i].name == path) {
			output = Metadata {NodeKind::File, files[i].size, files[i].mode, files[i].uid, files[i].gid, false};
			return true;
		}
	}

	uint16_t mode = 0;
	uint32_t uid = 0;
	uint32_t gid = 0;
	if (directory_metadata(path, mode, uid, gid)) {
		const bool writable = find_ram_directory(path) != nullptr;
		output = Metadata {NodeKind::Directory, 0, mode, uid, gid, writable};
		return true;
	}
	return false;
}

bool directory_exists(std::string_view path)
{
	path = normalize_directory_path(path);
	if (!mounted) {
		return false;
	}

	if (path.empty()) {
		return true;
	}
	if (path == "dev") {
		return true;
	}
	if (path == "proc") {
		return true;
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (is_descendant_of(files[i].name, path)) {
			return true;
		}
	}

	for (const auto& file : ram_files) {
		if (file.used && is_descendant_of(ram_name(file), path)) {
			return true;
		}
	}

	for (const auto& directory : ram_directories) {
		if (!directory.used) {
			continue;
		}

		const std::string_view name = ram_directory_name(directory);
		if (name == path || is_descendant_of(name, path)) {
			return true;
		}
	}
	return false;
}

bool list_directory(std::string_view path, DirectoryVisitor visitor, void* context)
{
	path = normalize_directory_path(path);
	if (visitor == nullptr || !directory_exists(path) || !can_read_directory(path)) {
		return false;
	}

	std::array<std::string_view, kMaxDirectoryEntries> emitted {};
	uint32_t emitted_count = 0;

	if (path.empty()) {
		if (!emit_directory_child("dev", NodeKind::Directory, 0, kDefaultDirectoryMode, 0, 0, false, path, emitted, emitted_count, visitor, context)) {
			return true;
		}
		if (!emit_directory_child("proc", NodeKind::Directory, 0, kDefaultDirectoryMode, 0, 0, false, path, emitted, emitted_count, visitor, context)) {
			return true;
		}
	} else if (path == "dev") {
		for (const auto& device_file : device_files) {
			build_device_file(device_file.name);
			if (!emit_directory_child(device_file.name, NodeKind::File, device_buffer.size, device_file.mode, 0, 0, device_file.writable, path, emitted, emitted_count, visitor, context)) {
				return true;
			}
		}
		return true;
	} else if (path == "proc") {
		for (const auto& proc_file : proc_files) {
			build_proc_file(proc_file.name);
			if (!emit_directory_child(proc_file.name, NodeKind::File, proc_buffer.size, 0444, 0, 0, false, path, emitted, emitted_count, visitor, context)) {
				return true;
			}
		}
		return true;
	}

	for (const auto& directory : ram_directories) {
		if (!directory.used) {
			continue;
		}

		if (!emit_directory_child(ram_directory_name(directory), NodeKind::Directory, 0, directory.mode, directory.uid, directory.gid, true, path, emitted, emitted_count, visitor, context)) {
			return true;
		}
	}

	for (uint32_t i = 0; i < ram_files_count; ++i) {
		if (!can_read(ram_file_views[i].mode, ram_file_views[i].uid, ram_file_views[i].gid)) {
			continue;
		}
		if (!emit_directory_child(ram_file_views[i].name, NodeKind::File, ram_file_views[i].size, ram_file_views[i].mode, ram_file_views[i].uid, ram_file_views[i].gid, true, path, emitted, emitted_count, visitor, context)) {
			return true;
		}
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (!can_read(files[i].mode, files[i].uid, files[i].gid)) {
			continue;
		}
		if (!emit_directory_child(files[i].name, NodeKind::File, files[i].size, files[i].mode, files[i].uid, files[i].gid, false, path, emitted, emitted_count, visitor, context)) {
			return true;
		}
	}

	return true;
}
}

