#include "nova/memory.hpp"
#include "nova/multiboot.hpp"
#include "nova/terminal.hpp"

#include <array>

namespace nova::memory {
namespace {
extern "C" uint8_t kernel_end;

constexpr uintptr_t kFrameSize = 4096;
constexpr uint32_t kMaxTrackedFrames = 262144;
constexpr uint32_t kBitmapWords = kMaxTrackedFrames / 32;

struct alignas(16) HeapBlock {
	size_t size;
	HeapBlock* next;
	bool free;
};

Info memory_info {};
std::array<uint32_t, kBitmapWords> frame_bitmap {};
uint32_t tracked_frames = 0;
HeapBlock* heap_head = nullptr;

uintptr_t align_up(uintptr_t value, size_t alignment)
{
	const uintptr_t mask = alignment - 1;
	return (value + mask) & ~mask;
}

uintptr_t align_down(uintptr_t value, size_t alignment)
{
	return value & ~(static_cast<uintptr_t>(alignment) - 1);
}

void set_frame_used(uint32_t frame)
{
	if (frame >= tracked_frames) {
		return;
	}

	const uint32_t word = frame / 32;
	const uint32_t bit = frame % 32;
	if ((frame_bitmap[word] & (1u << bit)) == 0) {
		frame_bitmap[word] |= (1u << bit);
		++memory_info.used_frames;
		--memory_info.free_frames;
	}
}

void set_frame_free(uint32_t frame)
{
	if (frame >= tracked_frames) {
		return;
	}

	const uint32_t word = frame / 32;
	const uint32_t bit = frame % 32;
	if ((frame_bitmap[word] & (1u << bit)) != 0) {
		frame_bitmap[word] &= ~(1u << bit);
		--memory_info.used_frames;
		++memory_info.free_frames;
	}
}

void reserve_range(uintptr_t start, uintptr_t length)
{
	const uintptr_t aligned_start = align_down(start, kFrameSize);
	const uintptr_t aligned_end = align_up(start + length, kFrameSize);

	for (uintptr_t address = aligned_start; address < aligned_end; address += kFrameSize) {
		set_frame_used(address / kFrameSize);
	}
}

void free_range(uintptr_t start, uintptr_t length)
{
	const uintptr_t aligned_start = align_up(start, kFrameSize);
	const uintptr_t aligned_end = align_down(start + length, kFrameSize);

	for (uintptr_t address = aligned_start; address < aligned_end; address += kFrameSize) {
		set_frame_free(address / kFrameSize);
	}
}

void initialize_frame_bitmap()
{
	tracked_frames = memory_info.total_kib / 4;
	if (tracked_frames > kMaxTrackedFrames) {
		tracked_frames = kMaxTrackedFrames;
	}

	memory_info.total_frames = tracked_frames;
	memory_info.used_frames = tracked_frames;
	memory_info.free_frames = 0;

	for (auto& word : frame_bitmap) {
		word = 0xFFFFFFFF;
	}
}

void initialize_from_memory_map(const multiboot::Info& boot_info)
{
	const uintptr_t mmap_end = boot_info.mmap_addr + boot_info.mmap_length;
	for (uintptr_t address = boot_info.mmap_addr; address < mmap_end;) {
		const auto& entry = *reinterpret_cast<const multiboot::MemoryMapEntry*>(address);
		if (entry.type == multiboot::kMemoryAvailable && entry.base_addr_high == 0 && entry.length_high == 0) {
			free_range(entry.base_addr_low, entry.length_low);
		}

		address += entry.size + sizeof(entry.size);
	}
}

void initialize_from_basic_memory()
{
	if (memory_info.total_kib > 1024) {
		free_range(1024 * 1024, static_cast<uintptr_t>(memory_info.total_kib - 1024) * 1024);
	}
}

void finish_reservations(uint32_t multiboot_info_addr, const multiboot::Info* boot_info)
{
	reserve_range(0, memory_info.heap_end);
	if (multiboot_info_addr != 0) {
		reserve_range(multiboot_info_addr, kFrameSize);
	}

	if (boot_info == nullptr) {
		return;
	}

	if (multiboot::has_memory_map(*boot_info)) {
		reserve_range(boot_info->mmap_addr, boot_info->mmap_length);
	}

	if (boot_info->mods_count == 0 || boot_info->mods_addr == 0) {
		return;
	}

	reserve_range(boot_info->mods_addr, boot_info->mods_count * sizeof(multiboot::Module));
	const auto* modules = reinterpret_cast<const multiboot::Module*>(boot_info->mods_addr);
	for (uint32_t i = 0; i < boot_info->mods_count; ++i) {
		if (modules[i].mod_end > modules[i].mod_start) {
			reserve_range(modules[i].mod_start, modules[i].mod_end - modules[i].mod_start);
		}
		if (modules[i].string != 0) {
			reserve_range(modules[i].string, kFrameSize);
		}
	}
}

void initialize_heap()
{
	heap_head = nullptr;
	memory_info.heap_used = 0;
	memory_info.heap_current = memory_info.heap_start;

	if (memory_info.heap_end <= memory_info.heap_start + sizeof(HeapBlock)) {
		return;
	}

	heap_head = reinterpret_cast<HeapBlock*>(memory_info.heap_start);
	heap_head->size = memory_info.heap_end - memory_info.heap_start - sizeof(HeapBlock);
	heap_head->next = nullptr;
	heap_head->free = true;
}

void split_block(HeapBlock& block, size_t bytes)
{
	if (block.size < bytes + sizeof(HeapBlock) + 16) {
		return;
	}

	const uintptr_t next_address = reinterpret_cast<uintptr_t>(&block) + sizeof(HeapBlock) + bytes;
	auto* next = reinterpret_cast<HeapBlock*>(next_address);
	next->size = block.size - bytes - sizeof(HeapBlock);
	next->next = block.next;
	next->free = true;

	block.size = bytes;
	block.next = next;
}

void coalesce_heap()
{
	for (HeapBlock* block = heap_head; block != nullptr && block->next != nullptr; block = block->next) {
		if (!block->free || !block->next->free) {
			continue;
		}

		block->size += sizeof(HeapBlock) + block->next->size;
		block->next = block->next->next;
	}
}
}

void initialize(uint32_t multiboot_magic, uint32_t multiboot_info_addr)
{
	memory_info = {};
	memory_info.heap_start = align_up(reinterpret_cast<uintptr_t>(&kernel_end), 16);
	memory_info.heap_current = memory_info.heap_start;
	memory_info.heap_end = memory_info.heap_start + 1024 * 1024;

	if (multiboot_magic != multiboot::kBootloaderMagic || multiboot_info_addr == 0) {
		terminal::set_color(terminal::Color::Yellow, terminal::Color::Black);
		terminal::write_line("[warn] Invalid Multiboot info; using 1 MiB bootstrap heap");
		terminal::set_color(terminal::Color::LightGreen, terminal::Color::Black);
		memory_info.total_kib = 16 * 1024;
		initialize_frame_bitmap();
		finish_reservations(multiboot_info_addr, nullptr);
		initialize_heap();
		return;
	}

	const auto& boot_info = *reinterpret_cast<const multiboot::Info*>(multiboot_info_addr);
	if (!multiboot::has_memory_info(boot_info)) {
		terminal::set_color(terminal::Color::Yellow, terminal::Color::Black);
		terminal::write_line("[warn] Multiboot memory info missing; using 1 MiB bootstrap heap");
		terminal::set_color(terminal::Color::LightGreen, terminal::Color::Black);
		memory_info.total_kib = 16 * 1024;
		initialize_frame_bitmap();
		finish_reservations(multiboot_info_addr, &boot_info);
		initialize_heap();
		return;
	}

	memory_info.lower_kib = boot_info.mem_lower;
	memory_info.upper_kib = boot_info.mem_upper;
	memory_info.total_kib = boot_info.mem_lower + boot_info.mem_upper + 1024;

	const uintptr_t memory_end = static_cast<uintptr_t>(memory_info.total_kib) * 1024;
	const uintptr_t preferred_heap_end = memory_info.heap_start + 4 * 1024 * 1024;
	memory_info.heap_end = preferred_heap_end < memory_end ? preferred_heap_end : memory_end;

	initialize_frame_bitmap();
	if (multiboot::has_memory_map(boot_info)) {
		initialize_from_memory_map(boot_info);
	} else {
		initialize_from_basic_memory();
	}
	finish_reservations(multiboot_info_addr, &boot_info);
	initialize_heap();
}

const Info& info()
{
	return memory_info;
}

void* allocate(size_t bytes, size_t alignment)
{
	if (bytes == 0 || heap_head == nullptr) {
		return nullptr;
	}

	if (alignment > 16) {
		return nullptr;
	}

	const size_t aligned_bytes = align_up(bytes, 16);
	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		if (!block->free || block->size < aligned_bytes) {
			continue;
		}

		split_block(*block, aligned_bytes);
		block->free = false;
		memory_info.heap_used += static_cast<uint32_t>(block->size);
		memory_info.heap_current = memory_info.heap_start + memory_info.heap_used;
		return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(block) + sizeof(HeapBlock));
	}

	return nullptr;
}

void deallocate(void* pointer)
{
	if (pointer == nullptr || heap_head == nullptr) {
		return;
	}

	const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
	if (address < memory_info.heap_start + sizeof(HeapBlock) || address >= memory_info.heap_end) {
		return;
	}

	auto* block = reinterpret_cast<HeapBlock*>(address - sizeof(HeapBlock));
	if (block->free) {
		return;
	}

	block->free = true;
	memory_info.heap_used -= static_cast<uint32_t>(block->size);
	memory_info.heap_current = memory_info.heap_start + memory_info.heap_used;
	coalesce_heap();
}

uintptr_t allocate_frame()
{
	for (uint32_t word = 0; word < kBitmapWords; ++word) {
		if (frame_bitmap[word] == 0xFFFFFFFF) {
			continue;
		}

		for (uint32_t bit = 0; bit < 32; ++bit) {
			const uint32_t frame = word * 32 + bit;
			if (frame >= tracked_frames) {
				return 0;
			}

			if ((frame_bitmap[word] & (1u << bit)) == 0) {
				set_frame_used(frame);
				return static_cast<uintptr_t>(frame) * kFrameSize;
			}
		}
	}

	return 0;
}

void free_frame(uintptr_t address)
{
	if ((address % kFrameSize) != 0) {
		return;
	}

	set_frame_free(address / kFrameSize);
}

bool owns_frame(uintptr_t address)
{
	return (address % kFrameSize) == 0 && (address / kFrameSize) < tracked_frames;
}
}
