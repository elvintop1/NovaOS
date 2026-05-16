#include "quantos/memory.hpp"
#include "quantos/multiboot.hpp"
#include "quantos/terminal.hpp"

#include <array>

namespace quantos::memory {
namespace {
extern "C" uint8_t kernel_end;

constexpr uintptr_t kFrameSize = 4096;
constexpr uint32_t kMaxTrackedFrames = 262144;
constexpr uint32_t kBitmapWords = kMaxTrackedFrames / 32;
constexpr size_t kDefaultHeapAlignment = 16;
constexpr size_t kMaxHeapAlignment = 4096;
constexpr uint32_t kAllocationMagic = 0x4E414C4C; // "NALL"

struct alignas(16) HeapBlock {
	size_t size;
	size_t requested;
	HeapBlock* next;
	bool free;
};

struct AllocationHeader {
	HeapBlock* block;
	size_t requested;
	uint32_t magic;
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

bool is_power_of_two(size_t value)
{
	return value != 0 && (value & (value - 1)) == 0;
}

bool normalize_alignment(size_t& alignment)
{
	if (alignment < kDefaultHeapAlignment) {
		alignment = kDefaultHeapAlignment;
	}

	return alignment <= kMaxHeapAlignment && is_power_of_two(alignment);
}

bool add_overflows(uintptr_t left, uintptr_t right)
{
	return left + right < left;
}

void zero_bytes(void* pointer, size_t bytes)
{
	auto* output = static_cast<uint8_t*>(pointer);
	for (size_t i = 0; i < bytes; ++i) {
		output[i] = 0;
	}
}

void copy_bytes(void* destination, const void* source, size_t bytes)
{
	auto* output = static_cast<uint8_t*>(destination);
	const auto* input = static_cast<const uint8_t*>(source);
	for (size_t i = 0; i < bytes; ++i) {
		output[i] = input[i];
	}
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
	memory_info.heap_capacity = 0;
	memory_info.heap_used = 0;
	memory_info.heap_reserved = 0;
	memory_info.heap_free = 0;
	memory_info.heap_largest_free = 0;
	memory_info.heap_allocations = 0;
	memory_info.heap_blocks = 0;
	memory_info.heap_free_blocks = 0;
	memory_info.heap_current = memory_info.heap_start;

	if (memory_info.heap_end <= memory_info.heap_start + sizeof(HeapBlock)) {
		return;
	}

	heap_head = reinterpret_cast<HeapBlock*>(memory_info.heap_start);
	heap_head->size = memory_info.heap_end - memory_info.heap_start - sizeof(HeapBlock);
	heap_head->requested = 0;
	heap_head->next = nullptr;
	heap_head->free = true;
}

void refresh_heap_info()
{
	memory_info.heap_capacity = 0;
	memory_info.heap_used = 0;
	memory_info.heap_reserved = 0;
	memory_info.heap_free = 0;
	memory_info.heap_largest_free = 0;
	memory_info.heap_allocations = 0;
	memory_info.heap_blocks = 0;
	memory_info.heap_free_blocks = 0;
	uintptr_t heap_current = memory_info.heap_start;

	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		++memory_info.heap_blocks;
		memory_info.heap_capacity += static_cast<uint32_t>(block->size);

		if (block->free) {
			++memory_info.heap_free_blocks;
			memory_info.heap_free += static_cast<uint32_t>(block->size);
			if (block->size > memory_info.heap_largest_free) {
				memory_info.heap_largest_free = static_cast<uint32_t>(block->size);
			}
			continue;
		}

		++memory_info.heap_allocations;
		memory_info.heap_used += static_cast<uint32_t>(block->requested);
		memory_info.heap_reserved += static_cast<uint32_t>(block->size);
		const uintptr_t block_end = reinterpret_cast<uintptr_t>(block) + sizeof(HeapBlock) + block->size;
		if (block_end > heap_current) {
			heap_current = block_end;
		}
	}

	memory_info.heap_current = heap_current;
}

void split_block(HeapBlock& block, size_t reserved_bytes)
{
	if (block.size < reserved_bytes + sizeof(HeapBlock) + 16) {
		return;
	}

	const uintptr_t next_address = reinterpret_cast<uintptr_t>(&block) + sizeof(HeapBlock) + reserved_bytes;
	auto* next = reinterpret_cast<HeapBlock*>(next_address);
	next->size = block.size - reserved_bytes - sizeof(HeapBlock);
	next->requested = 0;
	next->next = block.next;
	next->free = true;

	block.size = reserved_bytes;
	block.next = next;
}

void coalesce_heap()
{
	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		while (block->next != nullptr && block->free && block->next->free) {
			block->size += sizeof(HeapBlock) + block->next->size;
			block->next = block->next->next;
		}
	}
}

HeapBlock* find_block(HeapBlock* target)
{
	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		if (block == target) {
			return block;
		}
	}
	return nullptr;
}

AllocationHeader* header_from_pointer(void* pointer)
{
	if (pointer == nullptr || heap_head == nullptr) {
		return nullptr;
	}

	const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
	if (address < memory_info.heap_start + sizeof(HeapBlock) + sizeof(AllocationHeader) || address >= memory_info.heap_end) {
		return nullptr;
	}

	auto* allocation = reinterpret_cast<AllocationHeader*>(address - sizeof(AllocationHeader));
	if (allocation->magic != kAllocationMagic) {
		return nullptr;
	}

	HeapBlock* block = find_block(allocation->block);
	if (block == nullptr || block->free || block->requested != allocation->requested) {
		return nullptr;
	}

	return allocation;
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
		refresh_heap_info();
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
		refresh_heap_info();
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
	refresh_heap_info();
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

	if (!normalize_alignment(alignment)) {
		return nullptr;
	}

	if (bytes > static_cast<size_t>(memory_info.heap_end - memory_info.heap_start)) {
		return nullptr;
	}

	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		if (!block->free) {
			continue;
		}

		const uintptr_t usable_start = reinterpret_cast<uintptr_t>(block) + sizeof(HeapBlock);
		if (add_overflows(usable_start, sizeof(AllocationHeader))) {
			return nullptr;
		}

		const uintptr_t payload_start = align_up(usable_start + sizeof(AllocationHeader), alignment);
		if (add_overflows(payload_start, bytes)) {
			return nullptr;
		}

		const uintptr_t payload_end = payload_start + bytes;
		const uintptr_t allocation_end = align_up(payload_end, kDefaultHeapAlignment);
		if (allocation_end < payload_end) {
			return nullptr;
		}

		const uintptr_t usable_end = usable_start + block->size;
		if (allocation_end > usable_end) {
			continue;
		}

		const size_t reserved_bytes = allocation_end - usable_start;
		split_block(*block, reserved_bytes);
		block->free = false;
		block->requested = bytes;

		auto* allocation = reinterpret_cast<AllocationHeader*>(payload_start - sizeof(AllocationHeader));
		allocation->block = block;
		allocation->requested = bytes;
		allocation->magic = kAllocationMagic;

		refresh_heap_info();
		return reinterpret_cast<void*>(payload_start);
	}

	return nullptr;
}

void* allocate_zeroed(size_t count, size_t bytes, size_t alignment)
{
	if (count == 0 || bytes == 0) {
		return nullptr;
	}

	constexpr size_t kMaxSize = ~static_cast<size_t>(0);
	if (count > kMaxSize / bytes) {
		return nullptr;
	}

	const size_t total = count * bytes;
	void* pointer = allocate(total, alignment);
	if (pointer == nullptr) {
		return nullptr;
	}

	zero_bytes(pointer, total);
	return pointer;
}

void* reallocate(void* pointer, size_t bytes, size_t alignment)
{
	if (pointer == nullptr) {
		return allocate(bytes, alignment);
	}

	if (bytes == 0) {
		deallocate(pointer);
		return nullptr;
	}

	if (!normalize_alignment(alignment)) {
		return nullptr;
	}

	AllocationHeader* allocation = header_from_pointer(pointer);
	if (allocation == nullptr) {
		return nullptr;
	}

	HeapBlock* block = allocation->block;
	const size_t old_size = allocation->requested;
	if (bytes <= old_size) {
		allocation->requested = bytes;
		block->requested = bytes;
		refresh_heap_info();
		return pointer;
	}

	void* next = allocate(bytes, alignment);
	if (next == nullptr) {
		return nullptr;
	}

	copy_bytes(next, pointer, old_size);
	deallocate(pointer);
	return next;
}

void deallocate(void* pointer)
{
	AllocationHeader* allocation = header_from_pointer(pointer);
	if (allocation == nullptr) {
		return;
	}

	HeapBlock* block = allocation->block;

	allocation->magic = 0;
	allocation->block = nullptr;
	allocation->requested = 0;

	block->free = true;
	block->requested = 0;
	coalesce_heap();
	refresh_heap_info();
}

size_t allocation_size(void* pointer)
{
	AllocationHeader* allocation = header_from_pointer(pointer);
	if (allocation == nullptr) {
		return 0;
	}
	return allocation->requested;
}

bool validate_heap()
{
	if (heap_head == nullptr) {
		return memory_info.heap_capacity == 0 && memory_info.heap_allocations == 0;
	}

	if (reinterpret_cast<uintptr_t>(heap_head) != memory_info.heap_start) {
		return false;
	}

	for (HeapBlock* block = heap_head; block != nullptr; block = block->next) {
		const uintptr_t block_start = reinterpret_cast<uintptr_t>(block);
		if (block_start < memory_info.heap_start || add_overflows(block_start, sizeof(HeapBlock))) {
			return false;
		}

		const uintptr_t usable_start = block_start + sizeof(HeapBlock);
		if (add_overflows(usable_start, block->size)) {
			return false;
		}

		const uintptr_t usable_end = usable_start + block->size;
		if (usable_end > memory_info.heap_end) {
			return false;
		}

		if (!block->free && (block->requested == 0 || block->requested > block->size)) {
			return false;
		}

		if (block->free && block->requested != 0) {
			return false;
		}

		if (block->next == nullptr) {
			continue;
		}

		const uintptr_t next_start = reinterpret_cast<uintptr_t>(block->next);
		if (next_start != usable_end) {
			return false;
		}
	}

	return true;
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
