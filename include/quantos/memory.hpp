#pragma once

#include <stddef.h>
#include <stdint.h>

namespace quantos::memory {
struct Info {
	uint32_t lower_kib;
	uint32_t upper_kib;
	uint32_t total_kib;
	uint32_t total_frames;
	uint32_t used_frames;
	uint32_t free_frames;
	uintptr_t heap_start;
	uintptr_t heap_current;
	uintptr_t heap_end;
	uint32_t heap_capacity;
	uint32_t heap_used;
	uint32_t heap_reserved;
	uint32_t heap_free;
	uint32_t heap_largest_free;
	uint32_t heap_allocations;
	uint32_t heap_blocks;
	uint32_t heap_free_blocks;
};

void initialize(uint32_t multiboot_magic, uint32_t multiboot_info_addr);
const Info& info();
void* allocate(size_t bytes, size_t alignment = 8);
void* allocate_zeroed(size_t count, size_t bytes, size_t alignment = 8);
void* reallocate(void* pointer, size_t bytes, size_t alignment = 8);
void deallocate(void* pointer);
size_t allocation_size(void* pointer);
bool validate_heap();
uintptr_t allocate_frame();
void free_frame(uintptr_t address);
bool owns_frame(uintptr_t address);
}
