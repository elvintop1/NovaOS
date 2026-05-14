#include "nova/paging.hpp"

#include <array>

namespace nova::paging {
namespace {
constexpr uint32_t kPageSize4Mib = 4 * 1024 * 1024;
constexpr uint32_t kMaxDirectoryEntries = 1024;
constexpr uint32_t kPresent = 1 << 0;
constexpr uint32_t kWritable = 1 << 1;
constexpr uint32_t kPageSize = 1 << 7;

alignas(4096) std::array<uint32_t, kMaxDirectoryEntries> page_directory {};
bool enabled = false;
uint32_t mapped_mib = 0;
}

extern "C" void load_page_directory(uint32_t* directory);
extern "C" void enable_paging_4mib();

void initialize(uint32_t memory_kib)
{
	uint32_t entries = (memory_kib + 4095) / 4096;
	if (entries < 16) {
		entries = 16;
	}
	if (entries > kMaxDirectoryEntries) {
		entries = kMaxDirectoryEntries;
	}

	for (auto& entry : page_directory) {
		entry = 0;
	}

	for (uint32_t i = 0; i < entries; ++i) {
		page_directory[i] = (i * kPageSize4Mib) | kPresent | kWritable | kPageSize;
	}

	load_page_directory(page_directory.data());
	enable_paging_4mib();
	enabled = true;
	mapped_mib = entries * 4;
}

bool is_enabled()
{
	return enabled;
}

uint32_t mapped_mebibytes()
{
	return mapped_mib;
}
}
