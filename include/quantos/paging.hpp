#pragma once

#include <stdint.h>

namespace quantos::paging {
constexpr uint32_t kPageSize = 4096;

enum PageFlags : uint32_t {
	PagePresent = 1u << 0,
	PageWritable = 1u << 1,
	PageUser = 1u << 2,
	PageWriteThrough = 1u << 3,
	PageCacheDisable = 1u << 4,
	PageGlobal = 1u << 8,
};

void initialize(uint32_t memory_kib);
bool is_enabled();
uint32_t mapped_mebibytes();
uint32_t mapped_pages();
uintptr_t page_directory_address();
bool is_mapped(uintptr_t virtual_address);
bool translate(uintptr_t virtual_address, uintptr_t& physical_address);
bool map_page(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags = PageWritable);
bool unmap_page(uintptr_t virtual_address);
}
