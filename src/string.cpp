#include <stddef.h>
#include <stdint.h>

extern "C" void* memset(void* destination, int value, size_t count)
{
	auto* bytes = static_cast<uint8_t*>(destination);
	for (size_t i = 0; i < count; ++i) {
		bytes[i] = static_cast<uint8_t>(value);
	}
	return destination;
}

extern "C" void* memcpy(void* destination, const void* source, size_t count)
{
	auto* dst = static_cast<uint8_t*>(destination);
	const auto* src = static_cast<const uint8_t*>(source);
	for (size_t i = 0; i < count; ++i) {
		dst[i] = src[i];
	}
	return destination;
}

extern "C" void* memmove(void* destination, const void* source, size_t count)
{
	auto* dst = static_cast<uint8_t*>(destination);
	const auto* src = static_cast<const uint8_t*>(source);

	if (dst < src) {
		for (size_t i = 0; i < count; ++i) {
			dst[i] = src[i];
		}
	} else if (dst > src) {
		for (size_t i = count; i > 0; --i) {
			dst[i - 1] = src[i - 1];
		}
	}

	return destination;
}

extern "C" int memcmp(const void* left, const void* right, size_t count)
{
	const auto* a = static_cast<const uint8_t*>(left);
	const auto* b = static_cast<const uint8_t*>(right);
	for (size_t i = 0; i < count; ++i) {
		if (a[i] != b[i]) {
			return static_cast<int>(a[i]) - static_cast<int>(b[i]);
		}
	}
	return 0;
}

extern "C" size_t strlen(const char* text)
{
	size_t length = 0;
	while (text[length] != '\0') {
		++length;
	}
	return length;
}

