#pragma once

#include <stdint.h>
#include <string_view>

namespace nova::vfs {
struct File {
	std::string_view name;
	const uint8_t* data;
	uint32_t size;
};

void initialize();
bool is_mounted();
std::string_view root_source();
uint32_t file_count();
const File* file_at(uint32_t index);
const File* find(std::string_view path);
}

