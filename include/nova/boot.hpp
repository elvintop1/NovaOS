#pragma once

#include <stdint.h>

namespace nova::boot {
struct Info {
	uint32_t magic;
	uint32_t multiboot_info_addr;
	uint32_t flags;
	uint32_t modules_count;
	uint32_t modules_addr;
	uint32_t mmap_length;
	uint32_t mmap_addr;
};

void initialize(uint32_t multiboot_magic, uint32_t multiboot_info_addr);
const Info& info();
bool has_valid_multiboot();
}

