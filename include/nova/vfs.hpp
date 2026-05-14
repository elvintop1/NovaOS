#pragma once

#include <stdint.h>
#include <string_view>

namespace nova::vfs {
enum class NodeKind {
	File,
	Directory,
};

struct File {
	std::string_view name;
	const uint8_t* data;
	uint32_t size;
};

struct DirectoryEntry {
	std::string_view name;
	NodeKind kind;
	uint32_t size;
};

using DirectoryVisitor = bool (*)(const DirectoryEntry& entry, void* context);

void initialize();
bool is_mounted();
std::string_view root_source();
uint32_t file_count();
const File* file_at(uint32_t index);
const File* find(std::string_view path);
bool directory_exists(std::string_view path);
bool list_directory(std::string_view path, DirectoryVisitor visitor, void* context);
}

