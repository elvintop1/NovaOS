#pragma once

#include <stdint.h>

namespace quantos::cpu {
struct Info {
	char vendor[13];
	uint32_t features_edx;
	uint32_t features_ecx;
	bool has_apic;
	bool has_msr;
	bool has_pse;
	bool has_tsc;
};

void initialize();
const Info& info();
uint32_t read_cr2();
[[noreturn]] void halt();
void reboot();
}
