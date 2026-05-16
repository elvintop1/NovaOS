#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::syscall {
constexpr uint32_t kVector = 0x80;

enum Number : uint32_t {
	GetPid = 1,
	Uptime = 2,
	Yield = 3,
	Spawn = 4,
	Kill = 5,
	Sleep = 6,
	TaskCount = 7,
	Reap = 8,
	GetPriority = 9,
	SetPriority = 10,
	GetUid = 11,
	GetGid = 12,
	Login = 13,
};

struct [[gnu::packed]] Registers {
	uint32_t edi;
	uint32_t esi;
	uint32_t ebp;
	uint32_t original_esp;
	uint32_t ebx;
	uint32_t edx;
	uint32_t ecx;
	uint32_t eax;
};

uint32_t dispatch(uint32_t number, uint32_t arg0 = 0, uint32_t arg1 = 0, uint32_t arg2 = 0, uint32_t arg3 = 0);
uint32_t invoke(uint32_t number, uint32_t arg0 = 0, uint32_t arg1 = 0, uint32_t arg2 = 0, uint32_t arg3 = 0);
std::string_view name(uint32_t number);
}

extern "C" uint32_t syscall_handler(quantos::syscall::Registers* registers);
