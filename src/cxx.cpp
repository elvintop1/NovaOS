#include "nova/memory.hpp"
#include "nova/panic.hpp"

#include <stddef.h>

extern "C" {
void* __dso_handle = nullptr;
}

void* operator new(size_t size)
{
	return nova::memory::allocate(size);
}

void* operator new[](size_t size)
{
	return nova::memory::allocate(size);
}

void operator delete(void* pointer) noexcept
{
	nova::memory::deallocate(pointer);
}

void operator delete[](void* pointer) noexcept
{
	nova::memory::deallocate(pointer);
}

void operator delete(void* pointer, size_t) noexcept
{
	nova::memory::deallocate(pointer);
}

void operator delete[](void* pointer, size_t) noexcept
{
	nova::memory::deallocate(pointer);
}

extern "C" int __cxa_atexit(void (*)(void*), void*, void*)
{
	return 0;
}

extern "C" [[noreturn]] void __cxa_pure_virtual()
{
	nova::panic("pure virtual function call");
}

namespace std {
[[noreturn]] void terminate() noexcept
{
	nova::panic("std::terminate");
}
}
