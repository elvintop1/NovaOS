#pragma once

#include <stdint.h>

namespace quantos::multiboot {
constexpr uint32_t kBootloaderMagic = 0x2BADB002;

struct [[gnu::packed]] Info {
	uint32_t flags;
	uint32_t mem_lower;
	uint32_t mem_upper;
	uint32_t boot_device;
	uint32_t cmdline;
	uint32_t mods_count;
	uint32_t mods_addr;
	uint32_t syms[4];
	uint32_t mmap_length;
	uint32_t mmap_addr;
};

struct [[gnu::packed]] MemoryMapEntry {
	uint32_t size;
	uint32_t base_addr_low;
	uint32_t base_addr_high;
	uint32_t length_low;
	uint32_t length_high;
	uint32_t type;
};

struct [[gnu::packed]] Module {
	uint32_t mod_start;
	uint32_t mod_end;
	uint32_t string;
	uint32_t reserved;
};

constexpr uint32_t kMemoryAvailable = 1;

inline bool has_memory_info(const Info& info)
{
	return (info.flags & 0x1) != 0;
}

inline bool has_memory_map(const Info& info)
{
	return (info.flags & 0x40) != 0;
}
}
