#include "quantos/selftest.hpp"
#include "quantos/log.hpp"
#include "quantos/memory.hpp"
#include "quantos/paging.hpp"
#include "quantos/resource.hpp"
#include "quantos/security.hpp"
#include "quantos/serial.hpp"
#include "quantos/syscall.hpp"
#include "quantos/task.hpp"
#include "quantos/terminal.hpp"
#include "quantos/user.hpp"
#include "quantos/vfs.hpp"

namespace quantos::selftest {
namespace {
Summary summary {};

void serial_uint(uint32_t value)
{
	char digits[10];
	uint32_t length = 0;
	do {
		digits[length++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value != 0 && length < sizeof(digits));

	while (length > 0) {
		serial::write(digits[--length]);
	}
}

void emit(std::string_view text)
{
	terminal::write(text);
	serial::write(text);
}

void emit_line(std::string_view text)
{
	terminal::write_line(text);
	serial::write(text);
	serial::write("\n");
}

bool contains(std::string_view text, std::string_view needle)
{
	if (needle.empty()) {
		return true;
	}
	if (needle.size() > text.size()) {
		return false;
	}

	for (size_t i = 0; i <= text.size() - needle.size(); ++i) {
		if (text.substr(i, needle.size()) == needle) {
			return true;
		}
	}
	return false;
}

std::string_view file_text(const vfs::File& file)
{
	return std::string_view(reinterpret_cast<const char*>(file.data), file.size);
}

bool file_contains(std::string_view path, std::string_view needle)
{
	const vfs::File* file = vfs::find(path);
	return file != nullptr && contains(file_text(*file), needle);
}

bool check(bool condition, std::string_view name)
{
	if (condition) {
		++summary.passed;
		serial::write("[selftest] PASS ");
		serial::write(name);
		serial::write("\n");
		terminal::write("[pass] ");
		terminal::write_line(name);
		return true;
	}

	++summary.failed;
	serial::write("[selftest] FAIL ");
	serial::write(name);
	serial::write("\n");
	terminal::write("[fail] ");
	terminal::write_line(name);
	return false;
}

bool matches_suite(std::string_view requested, std::string_view name)
{
	return requested.empty() || requested == "all" || requested == name;
}

bool known_suite(std::string_view suite)
{
	return suite.empty()
		|| suite == "all"
		|| suite == "boot"
		|| suite == "vfs"
		|| suite == "devfs"
		|| suite == "log"
		|| suite == "security"
		|| suite == "limits"
		|| suite == "procfs"
		|| suite == "users"
		|| suite == "tasks"
		|| suite == "syscall";
}

struct CountContext {
	uint32_t entries;
};

bool count_entry(const vfs::DirectoryEntry&, void* context)
{
	auto* count = static_cast<CountContext*>(context);
	if (count != nullptr) {
		++count->entries;
	}
	return true;
}

uint32_t count_directory(std::string_view path)
{
	CountContext context {0};
	if (!vfs::list_directory(path, count_entry, &context)) {
		return 0;
	}
	return context.entries;
}

bool all_zero(const vfs::File& file)
{
	for (uint32_t i = 0; i < file.size; ++i) {
		if (file.data[i] != 0) {
			return false;
		}
	}
	return true;
}

void cleanup_ramfs()
{
	user::login("root");
	vfs::remove_file("tmp/selftest/a.txt");
	vfs::remove_file("tmp/selftest/b.txt");
	vfs::remove_file("tmp/selftest/c.txt");
	vfs::remove_file("home/user/selftest-user.txt");
	vfs::remove_file("tmp/guest/selftest-guest.txt");
	vfs::remove_directory("tmp/selftest");
}

void run_boot_tests()
{
	emit_line("[selftest] suite boot");
	check(memory::info().total_kib > 0, "memory detected");
	check(memory::validate_heap(), "heap metadata valid");
	check(paging::is_enabled(), "paging enabled");
	check(vfs::is_mounted(), "vfs mounted");
	check(vfs::directory_exists("dev"), "devfs directory exists");
	check(vfs::directory_exists("proc"), "procfs directory exists");
}

void run_vfs_tests()
{
	emit_line("[selftest] suite vfs");
	cleanup_ramfs();

	check(vfs::create_directory("tmp/selftest"), "ramfs mkdir tmp/selftest");
	check(vfs::write_file("tmp/selftest/a.txt", "alpha"), "ramfs write file");
	check(vfs::append_file("tmp/selftest/a.txt", " beta"), "ramfs append file");
	check(file_contains("tmp/selftest/a.txt", "alpha beta"), "ramfs read appended contents");
	check(vfs::copy_file("tmp/selftest/a.txt", "tmp/selftest/b.txt"), "ramfs copy file");
	check(vfs::rename_file("tmp/selftest/b.txt", "tmp/selftest/c.txt"), "ramfs rename file");

	vfs::Metadata metadata {};
	check(vfs::metadata("tmp/selftest/c.txt", metadata) && metadata.kind == vfs::NodeKind::File, "ramfs file metadata");
	check(vfs::chmod("tmp/selftest/c.txt", 0600), "ramfs chmod file");
	check(vfs::metadata("tmp/selftest/c.txt", metadata) && metadata.mode == 0600, "ramfs chmod visible");
	check(vfs::chown("tmp/selftest/c.txt", 1000, 1000), "ramfs chown file");
	check(vfs::metadata("tmp/selftest/c.txt", metadata) && metadata.uid == 1000 && metadata.gid == 1000, "ramfs chown visible");
	check(vfs::copy_file("tmp/selftest/c.txt", "dev/null"), "ramfs copy into dev null");

	check(vfs::remove_file("tmp/selftest/a.txt"), "ramfs remove source file");
	check(vfs::remove_file("tmp/selftest/c.txt"), "ramfs remove renamed file");
	check(vfs::remove_directory("tmp/selftest"), "ramfs rmdir selftest");
}

void run_devfs_tests()
{
	emit_line("[selftest] suite devfs");
	vfs::Metadata metadata {};
	check(vfs::metadata("dev/null", metadata) && metadata.writable && metadata.mode == 0666, "dev null metadata");
	check(vfs::metadata("dev/nul", metadata) && metadata.writable && metadata.mode == 0666, "dev nul metadata");
	check(vfs::write_file("dev/null", "discarded"), "dev null write");
	check(vfs::write_file("dev/nul", "discarded"), "dev nul write");
	check(!vfs::write_file("dev/zero", "x"), "dev zero rejects writes");
	check(vfs::write_file("dev/console", "selftest console write"), "dev console write");
	check(vfs::write_file("dev/kmsg", "selftest kmsg write"), "dev kmsg write");

	const vfs::File* zero = vfs::find("dev/zero");
	check(zero != nullptr && zero->size == 64 && all_zero(*zero), "dev zero reads zero bytes");
	check(file_contains("dev/random", " "), "dev random produces sample");
	check(file_contains("dev/uptime", "seconds"), "dev uptime readable");
	check(file_contains("dev/kmsg", "selftest kmsg write"), "dev kmsg readable");
	check(count_directory("dev") >= 9, "dev directory listing");
}

void run_security_tests()
{
	emit_line("[selftest] suite security");
	user::login("root");
	security::reset();
	check(security::has(security::Capability::SystemAdmin), "root has system-admin capability");
	check(security::has(security::Capability::TaskManage), "root has task-manage capability");
	check(file_contains("proc/security", "capability+unix-mode-bits"), "proc security model visible");

	check(security::drop(security::Capability::LogWrite), "capdrop log-write");
	check(!security::has(security::Capability::LogWrite), "capdrop removed log-write");
	check(!vfs::write_file("dev/kmsg", "selftest denied kmsg"), "log write denied after capdrop");
	check(file_contains("proc/audit", "denied"), "proc audit records deny count");
	security::reset();
	check(vfs::write_file("dev/kmsg", "selftest allowed kmsg"), "log write restored after capreset");

	user::login("guest");
	check(!security::has(security::Capability::LogWrite), "guest lacks log-write capability");
	check(!security::switch_user("root"), "guest cannot switch to root through security");
	user::login("root");
	security::reset();
}

void run_log_tests()
{
	emit_line("[selftest] suite log");
	const uint32_t before = log::entry_count();
	log::info("selftest log info marker");
	log::warn("selftest log warn marker");
	check(log::entry_count() >= before + 2, "log entry count increments");
	check(file_contains("proc/kmsg", "selftest log info marker"), "proc kmsg includes info marker");
	check(file_contains("proc/kmsg", "selftest log warn marker"), "proc kmsg includes warn marker");
	check(file_contains("proc/logstats", "entries"), "proc logstats entries");
	check(vfs::write_file("dev/kmsg", "selftest dev kmsg marker"), "dev kmsg accepts writes");
	check(file_contains("proc/kmsg", "selftest dev kmsg marker"), "dev kmsg writes feed proc kmsg");
}

void run_limit_tests()
{
	emit_line("[selftest] suite limits");
	user::login("root");
	security::reset();
	resource::initialize();
	check(file_contains("proc/limits", "ram_bytes"), "proc limits readable");

	user::login("guest");
	security::reset();
	check(vfs::write_file("tmp/guest/limit-small.txt", "ok"), "guest writes within byte quota");
	constexpr std::string_view large =
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
		"0123456789abcdef0123456789abcdef";
	check(!vfs::write_file("tmp/guest/limit-big.txt", large), "guest ram byte quota denies large write");
	check(file_contains("proc/limits", "last: deny"), "proc limits records deny");

	const task::SpawnResult first = task::spawn("counter", 1);
	check(first.ok, "guest task quota allows first task");
	const task::SpawnResult second = task::spawn("counter", 1);
	check(!second.ok, "guest task quota denies second task");
	if (first.ok) {
		task::kill(first.pid);
		task::reap_stopped();
	}

	user::login("root");
	security::reset();
	vfs::remove_file("tmp/guest/limit-small.txt");
}

void run_procfs_tests()
{
	emit_line("[selftest] suite procfs");
	check(file_contains("proc/version", "QuantOS"), "proc version names QuantOS");
	check(file_contains("proc/version", "devfs"), "proc version includes devfs stage");
	check(file_contains("proc/filesystems", "devfs"), "proc filesystems includes devfs");
	check(file_contains("proc/filesystems", "procfs"), "proc filesystems includes procfs");
	check(file_contains("proc/mounts", "/dev devfs"), "proc mounts includes devfs");
	check(file_contains("proc/users", "root"), "proc users includes root");
	check(file_contains("proc/users", "guest"), "proc users includes guest");
	check(file_contains("proc/tasks", "pid"), "proc tasks has header");
	log::info("selftest procfs kmsg marker");
	check(file_contains("proc/kmsg", "selftest procfs kmsg marker"), "proc kmsg readable");
	check(file_contains("proc/logstats", "entries"), "proc logstats readable");
	check(file_contains("proc/security", "effective"), "proc security readable");
	check(file_contains("proc/audit", "allowed"), "proc audit readable");
	check(file_contains("proc/limits", "ram_files"), "proc limits readable");
	check(count_directory("proc") >= 13, "proc directory listing");
}

void run_user_tests()
{
	emit_line("[selftest] suite users");
	cleanup_ramfs();

	check(user::login("user") && user::uid() == 1000, "login user");
	check(vfs::write_file("home/user/selftest-user.txt", "private"), "user writes home file");
	check(vfs::chmod("home/user/selftest-user.txt", 0600), "user chmod own file");

	check(user::login("guest") && user::uid() == 65534, "login guest");
	check(vfs::find("home/user/selftest-user.txt") == nullptr, "guest cannot read private user file");
	check(!vfs::write_file("home/user/guest-denied.txt", "no"), "guest cannot write user home");
	check(vfs::write_file("tmp/guest/selftest-guest.txt", "ok"), "guest writes guest tmp");

	check(user::login("root") && user::is_root(), "login root");
	check(vfs::find("home/user/selftest-user.txt") != nullptr, "root can read private user file");
	vfs::remove_file("home/user/selftest-user.txt");
	vfs::remove_file("tmp/guest/selftest-guest.txt");
}

void run_task_tests()
{
	emit_line("[selftest] suite tasks");
	check(task::task_count() >= 1, "task table has idle task");
	check(!task::set_priority(1, task::kDefaultPriority), "system task priority protected");
	check(!task::spawn("missing-program", 0).ok, "unknown task program rejected");

	const task::SpawnResult spawned = task::spawn("counter", 1);
	check(spawned.ok && spawned.pid != 0, "task spawn counter");
	if (spawned.ok) {
		check(task::set_priority(spawned.pid, 20), "task set priority");
		check(task::priority(spawned.pid) == 20, "task priority visible");
		check(task::kill(spawned.pid), "task kill");
		check(task::reap_stopped() >= 1, "task reap stopped");
		check(task::find(spawned.pid) == nullptr, "task removed after reap");
	}
}

void run_syscall_tests()
{
	emit_line("[selftest] suite syscall");
	user::login("root");
	check(syscall::invoke(syscall::GetPid) == task::current_pid(), "syscall getpid");
	check(syscall::invoke(syscall::GetUid) == user::uid(), "syscall getuid");
	check(syscall::invoke(syscall::GetGid) == user::gid(), "syscall getgid");
	check(syscall::invoke(syscall::TaskCount) == task::task_count(), "syscall taskcount");

	constexpr std::string_view program = "counter";
	const uint32_t pid = syscall::invoke(
		syscall::Spawn,
		reinterpret_cast<uint32_t>(program.data()),
		static_cast<uint32_t>(program.size()),
		1);
	check(pid != 0, "syscall spawn counter");
	if (pid != 0) {
		check(syscall::invoke(syscall::SetPriority, pid, 18) == 0, "syscall setpriority");
		check(syscall::invoke(syscall::GetPriority, pid) == 18, "syscall getpriority");
		check(syscall::invoke(syscall::Kill, pid) == 0, "syscall kill");
		check(syscall::invoke(syscall::Reap) >= 1, "syscall reap");
	}

	constexpr std::string_view guest = "guest";
	check(syscall::invoke(
		syscall::Login,
		reinterpret_cast<uint32_t>(guest.data()),
		static_cast<uint32_t>(guest.size())) == 0 && user::uid() == 65534,
		"syscall login guest");
	user::login("root");
}
}

Summary run(std::string_view suite)
{
	if (suite == "quick") {
		suite = "all";
	}

	summary = {};
	const std::string_view original_user = user::current().name;

	emit("[selftest] start suite=");
	emit_line(suite.empty() ? "all" : suite);

	if (!known_suite(suite)) {
		check(false, "unknown selftest suite");
	} else {
		user::login("root");
		if (matches_suite(suite, "boot")) {
			run_boot_tests();
		}
		if (matches_suite(suite, "vfs")) {
			run_vfs_tests();
		}
		if (matches_suite(suite, "devfs")) {
			run_devfs_tests();
		}
		if (matches_suite(suite, "log")) {
			run_log_tests();
		}
		if (matches_suite(suite, "security")) {
			run_security_tests();
		}
		if (matches_suite(suite, "limits")) {
			run_limit_tests();
		}
		if (matches_suite(suite, "procfs")) {
			run_procfs_tests();
		}
		if (matches_suite(suite, "users")) {
			run_user_tests();
		}
		if (matches_suite(suite, "tasks")) {
			run_task_tests();
		}
		if (matches_suite(suite, "syscall")) {
			run_syscall_tests();
		}
	}

	user::login(original_user);
	cleanup_ramfs();
	user::login(original_user);

	emit("[selftest] passed=");
	terminal::write_uint(summary.passed);
	serial_uint(summary.passed);
	emit(" failed=");
	terminal::write_uint(summary.failed);
	serial_uint(summary.failed);
	emit_line("");

	if (summary.failed == 0) {
		emit_line("SELFTEST PASS");
	} else {
		emit_line("SELFTEST FAIL");
	}

	return summary;
}
}
