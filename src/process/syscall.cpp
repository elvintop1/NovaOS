#include "quantos/syscall.hpp"
#include "quantos/security.hpp"
#include "quantos/task.hpp"
#include "quantos/timer.hpp"
#include "quantos/user.hpp"

namespace quantos::syscall {
namespace {
std::string_view string_argument(uint32_t address, uint32_t length)
{
	if (address == 0 || length == 0 || length > 64) {
		return {};
	}
	return {reinterpret_cast<const char*>(address), length};
}
}

uint32_t dispatch(uint32_t number, uint32_t arg0, uint32_t arg1, uint32_t arg2, uint32_t)
{
	switch (number) {
	case GetPid:
		return task::current_pid();
	case Uptime:
		return timer::uptime_seconds();
	case Yield:
		task::yield();
		return 0;
	case Spawn: {
		if (!security::require(security::Capability::TaskManage, "sys.spawn", string_argument(arg0, arg1))) {
			return 0;
		}
		const task::SpawnResult result = task::spawn(string_argument(arg0, arg1), arg2);
		return result.ok ? result.pid : 0;
	}
	case Kill:
		if (!security::require(security::Capability::TaskManage, "sys.kill", "pid")) {
			return 1;
		}
		return task::kill(arg0) ? 0 : 1;
	case Sleep:
		if (!security::require(security::Capability::TaskManage, "sys.sleep", "pid")) {
			return 1;
		}
		return task::sleep(arg0, arg1) ? 0 : 1;
	case TaskCount:
		return task::task_count();
	case Reap:
		if (!security::require(security::Capability::TaskManage, "sys.reap", "tasks")) {
			return 0;
		}
		return task::reap_stopped();
	case GetPriority:
		return task::priority(arg0);
	case SetPriority:
		if (!security::require(security::Capability::TaskManage, "sys.setpriority", "pid")) {
			return 1;
		}
		return task::set_priority(arg0, arg1) ? 0 : 1;
	case GetUid:
		return user::uid();
	case GetGid:
		return user::gid();
	case Login:
		return security::switch_user(string_argument(arg0, arg1)) ? 0 : 1;
	default:
		return 0xFFFFFFFFu;
	}
}

uint32_t invoke(uint32_t number, uint32_t arg0, uint32_t arg1, uint32_t arg2, uint32_t arg3)
{
	uint32_t result = 0;
	asm volatile(
		"int $0x80"
		: "=a"(result)
		: "a"(number), "b"(arg0), "c"(arg1), "d"(arg2), "S"(arg3)
		: "memory");
	return result;
}

std::string_view name(uint32_t number)
{
	switch (number) {
	case GetPid:
		return "getpid";
	case Uptime:
		return "uptime";
	case Yield:
		return "yield";
	case Spawn:
		return "spawn";
	case Kill:
		return "kill";
	case Sleep:
		return "sleep";
	case TaskCount:
		return "task_count";
	case Reap:
		return "reap";
	case GetPriority:
		return "getpriority";
	case SetPriority:
		return "setpriority";
	case GetUid:
		return "getuid";
	case GetGid:
		return "getgid";
	case Login:
		return "login";
	default:
		return "unknown";
	}
}
}

extern "C" uint32_t syscall_handler(quantos::syscall::Registers* registers)
{
	if (registers == nullptr) {
		return 0xFFFFFFFFu;
	}

	return quantos::syscall::dispatch(
		registers->eax,
		registers->ebx,
		registers->ecx,
		registers->edx,
		registers->esi);
}
