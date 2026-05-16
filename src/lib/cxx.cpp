#include "quantos/memory.hpp"
#include "quantos/panic.hpp"

#include <new>
#include <stddef.h>

extern "C" {
void* __dso_handle = nullptr;
}

namespace {
void* allocate_or_panic(size_t size, size_t alignment = 16)
{
	if (size == 0) {
		size = 1;
	}

	void* pointer = quantos::memory::allocate(size, alignment);
	if (pointer == nullptr) {
		quantos::panic("kernel heap allocation failed");
	}
	return pointer;
}

void* allocate_nothrow(size_t size, size_t alignment = 16) noexcept
{
	if (size == 0) {
		size = 1;
	}
	return quantos::memory::allocate(size, alignment);
}
}

extern "C" void* malloc(size_t size)
{
	return quantos::memory::allocate(size);
}

extern "C" void* calloc(size_t count, size_t size)
{
	return quantos::memory::allocate_zeroed(count, size);
}

extern "C" void* realloc(void* pointer, size_t size)
{
	return quantos::memory::reallocate(pointer, size);
}

extern "C" void free(void* pointer)
{
	quantos::memory::deallocate(pointer);
}

void* operator new(size_t size)
{
	return allocate_or_panic(size);
}

void* operator new[](size_t size)
{
	return allocate_or_panic(size);
}

void* operator new(size_t size, const std::nothrow_t&) noexcept
{
	return allocate_nothrow(size);
}

void* operator new[](size_t size, const std::nothrow_t&) noexcept
{
	return allocate_nothrow(size);
}

void* operator new(size_t size, std::align_val_t alignment)
{
	return allocate_or_panic(size, static_cast<size_t>(alignment));
}

void* operator new[](size_t size, std::align_val_t alignment)
{
	return allocate_or_panic(size, static_cast<size_t>(alignment));
}

void* operator new(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
	return allocate_nothrow(size, static_cast<size_t>(alignment));
}

void* operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
	return allocate_nothrow(size, static_cast<size_t>(alignment));
}

void operator delete(void* pointer) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete(void* pointer, size_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer, size_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete(void* pointer, const std::nothrow_t&) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer, const std::nothrow_t&) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete(void* pointer, std::align_val_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer, std::align_val_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete(void* pointer, size_t, std::align_val_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer, size_t, std::align_val_t) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete(void* pointer, std::align_val_t, const std::nothrow_t&) noexcept
{
	quantos::memory::deallocate(pointer);
}

void operator delete[](void* pointer, std::align_val_t, const std::nothrow_t&) noexcept
{
	quantos::memory::deallocate(pointer);
}

extern "C" int __cxa_atexit(void (*)(void*), void*, void*)
{
	return 0;
}

extern "C" [[noreturn]] void __cxa_pure_virtual()
{
	quantos::panic("pure virtual function call");
}

namespace std {
const nothrow_t nothrow;

[[noreturn]] void terminate() noexcept
{
	quantos::panic("std::terminate");
}
}
