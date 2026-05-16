#include "quantos/gdt.hpp"

#include <stdint.h>

namespace quantos::gdt {
namespace {
struct [[gnu::packed]] Entry {
	uint16_t limit_low;
	uint16_t base_low;
	uint8_t base_middle;
	uint8_t access;
	uint8_t granularity;
	uint8_t base_high;
};

struct [[gnu::packed]] Pointer {
	uint16_t limit;
	uint32_t base;
};

Entry entries[3];
Pointer pointer;

Entry make_entry(uint32_t base, uint32_t limit, uint8_t access, uint8_t granularity)
{
	Entry entry {};
	entry.limit_low = limit & 0xFFFF;
	entry.base_low = base & 0xFFFF;
	entry.base_middle = (base >> 16) & 0xFF;
	entry.access = access;
	entry.granularity = ((limit >> 16) & 0x0F) | (granularity & 0xF0);
	entry.base_high = (base >> 24) & 0xFF;
	return entry;
}
}

extern "C" void load_gdt(Pointer* pointer);

void initialize()
{
	entries[0] = make_entry(0, 0, 0, 0);
	entries[1] = make_entry(0, 0xFFFFF, 0x9A, 0xCF);
	entries[2] = make_entry(0, 0xFFFFF, 0x92, 0xCF);

	pointer.limit = sizeof(entries) - 1;
	pointer.base = reinterpret_cast<uint32_t>(&entries);

	load_gdt(&pointer);
}
}

