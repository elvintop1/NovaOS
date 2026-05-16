#include "quantos/cpu.hpp"
#include "quantos/port.hpp"

namespace quantos::cpu {
namespace {
Info cpu_info {};

void cpuid(uint32_t leaf, uint32_t& eax, uint32_t& ebx, uint32_t& ecx, uint32_t& edx)
{
	asm volatile(
		"cpuid"
		: "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
		: "a"(leaf), "c"(0)
	);
}
}

void initialize()
{
	uint32_t eax = 0;
	uint32_t ebx = 0;
	uint32_t ecx = 0;
	uint32_t edx = 0;

	cpuid(0, eax, ebx, ecx, edx);
	reinterpret_cast<uint32_t*>(cpu_info.vendor)[0] = ebx;
	reinterpret_cast<uint32_t*>(cpu_info.vendor)[1] = edx;
	reinterpret_cast<uint32_t*>(cpu_info.vendor)[2] = ecx;
	cpu_info.vendor[12] = '\0';

	cpuid(1, eax, ebx, ecx, edx);
	cpu_info.features_ecx = ecx;
	cpu_info.features_edx = edx;
	cpu_info.has_tsc = (edx & (1 << 4)) != 0;
	cpu_info.has_msr = (edx & (1 << 5)) != 0;
	cpu_info.has_pse = (edx & (1 << 3)) != 0;
	cpu_info.has_apic = (edx & (1 << 9)) != 0;
}

const Info& info()
{
	return cpu_info;
}

uint32_t read_cr2()
{
	uint32_t value;
	asm volatile("mov %%cr2, %0" : "=r"(value));
	return value;
}

[[noreturn]] void halt()
{
	for (;;) {
		asm volatile("cli; hlt");
	}
}

void reboot()
{
	while ((port::inb(0x64) & 0x02) != 0) {
	}

	port::outb(0x64, 0xFE);
	halt();
}
}
