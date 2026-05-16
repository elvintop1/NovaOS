#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::boot {
struct Info {
	uint32_t magic;
	uint32_t multiboot_info_addr;
	uint32_t flags;
	uint32_t modules_count;
	uint32_t modules_addr;
	uint32_t mmap_length;
	uint32_t mmap_addr;
	uint32_t cmdline_addr;
};

void initialize(uint32_t multiboot_magic, uint32_t multiboot_info_addr);
const Info& info();
bool has_valid_multiboot();
std::string_view command_line();
bool has_argument(std::string_view argument);
}
