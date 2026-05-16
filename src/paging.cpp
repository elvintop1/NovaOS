#include "quantos/paging.hpp"

#include <array>

namespace quantos::paging {
namespace {
constexpr uint32_t kEntriesPerTable = 1024;
constexpr uint32_t kMaxPageCount = kEntriesPerTable * kEntriesPerTable;
constexpr uint32_t kPageMask = 0xFFFFF000u;
constexpr uint32_t kEntryFlagsMask = 0x00000FFFu;
constexpr uint64_t kMinimumIdentityBytes = 64ull * 1024ull * 1024ull;

using PageTable = std::array<uint32_t, kEntriesPerTable>;

alignas(kPageSize) std::array<uint32_t, kEntriesPerTable> page_directory {};
alignas(kPageSize) std::array<PageTable, kEntriesPerTable> page_tables {};
std::array<bool, kEntriesPerTable> page_table_initialized {};
bool enabled = false;
uint32_t mapped_page_count = 0;

uint32_t directory_index(uintptr_t address)
{
	return static_cast<uint32_t>((address >> 22) & 0x3FFu);
}

uint32_t table_index(uintptr_t address)
{
	return static_cast<uint32_t>((address >> 12) & 0x3FFu);
}

uintptr_t align_down_page(uintptr_t address)
{
	return address & ~(static_cast<uintptr_t>(kPageSize) - 1u);
}

void clear_table(uint32_t directory)
{
	for (auto& entry : page_tables[directory]) {
		entry = 0;
	}
	page_table_initialized[directory] = true;
}

bool ensure_page_table(uint32_t directory, uint32_t flags)
{
	if ((page_directory[directory] & PagePresent) != 0) {
		return true;
	}

	if (!page_table_initialized[directory]) {
		clear_table(directory);
	}

	const uintptr_t table_address = reinterpret_cast<uintptr_t>(page_tables[directory].data());
	page_directory[directory] = static_cast<uint32_t>(table_address) |
		PagePresent |
		PageWritable |
		(flags & (PageUser | PageWriteThrough | PageCacheDisable));
	return true;
}
}

extern "C" void load_page_directory(uint32_t* directory);
extern "C" void enable_paging();
extern "C" void flush_tlb_page(uintptr_t address);

void initialize(uint32_t memory_kib)
{
	for (auto& entry : page_directory) {
		entry = 0;
	}
	for (auto& initialized : page_table_initialized) {
		initialized = false;
	}

	enabled = false;
	mapped_page_count = 0;

	uint64_t identity_bytes = static_cast<uint64_t>(memory_kib) * 1024ull;
	if (identity_bytes < kMinimumIdentityBytes) {
		identity_bytes = kMinimumIdentityBytes;
	}

	uint64_t pages = (identity_bytes + kPageSize - 1u) / kPageSize;
	if (pages > kMaxPageCount) {
		pages = kMaxPageCount;
	}

	for (uint32_t page = 0; page < static_cast<uint32_t>(pages); ++page) {
		const uintptr_t address = static_cast<uintptr_t>(page) * kPageSize;
		map_page(address, address, PageWritable);
	}

	load_page_directory(page_directory.data());
	enable_paging();
	enabled = true;
}

bool is_enabled()
{
	return enabled;
}

uint32_t mapped_mebibytes()
{
	const uint64_t bytes = static_cast<uint64_t>(mapped_page_count) * kPageSize;
	return static_cast<uint32_t>(bytes / (1024u * 1024u));
}

uint32_t mapped_pages()
{
	return mapped_page_count;
}

uintptr_t page_directory_address()
{
	return reinterpret_cast<uintptr_t>(page_directory.data());
}

bool is_mapped(uintptr_t virtual_address)
{
	const uint32_t directory = directory_index(virtual_address);
	if ((page_directory[directory] & PagePresent) == 0) {
		return false;
	}

	return (page_tables[directory][table_index(virtual_address)] & PagePresent) != 0;
}

bool translate(uintptr_t virtual_address, uintptr_t& physical_address)
{
	const uint32_t directory = directory_index(virtual_address);
	if ((page_directory[directory] & PagePresent) == 0) {
		return false;
	}

	const uint32_t entry = page_tables[directory][table_index(virtual_address)];
	if ((entry & PagePresent) == 0) {
		return false;
	}

	physical_address = (entry & kPageMask) | (virtual_address & (kPageSize - 1u));
	return true;
}

bool map_page(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags)
{
	const uintptr_t virtual_page = align_down_page(virtual_address);
	const uintptr_t physical_page = align_down_page(physical_address);
	const uint32_t directory = directory_index(virtual_page);
	const uint32_t table = table_index(virtual_page);

	if (!ensure_page_table(directory, flags)) {
		return false;
	}

	uint32_t& entry = page_tables[directory][table];
	if ((entry & PagePresent) == 0) {
		++mapped_page_count;
	}

	entry = static_cast<uint32_t>(physical_page) | PagePresent | (flags & kEntryFlagsMask);
	if (enabled) {
		flush_tlb_page(virtual_page);
	}
	return true;
}

bool unmap_page(uintptr_t virtual_address)
{
	const uintptr_t virtual_page = align_down_page(virtual_address);
	const uint32_t directory = directory_index(virtual_page);
	const uint32_t table = table_index(virtual_page);

	if ((page_directory[directory] & PagePresent) == 0) {
		return false;
	}

	uint32_t& entry = page_tables[directory][table];
	if ((entry & PagePresent) == 0) {
		return false;
	}

	entry = 0;
	if (mapped_page_count > 0) {
		--mapped_page_count;
	}
	if (enabled) {
		flush_tlb_page(virtual_page);
	}
	return true;
}
}
