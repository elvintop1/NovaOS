#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::vfs {
constexpr uint16_t kModeOtherExecute = 0001;
constexpr uint16_t kModeOtherWrite = 0002;
constexpr uint16_t kModeOtherRead = 0004;
constexpr uint16_t kModeGroupExecute = 0010;
constexpr uint16_t kModeGroupWrite = 0020;
constexpr uint16_t kModeGroupRead = 0040;
constexpr uint16_t kModeOwnerExecute = 0100;
constexpr uint16_t kModeOwnerWrite = 0200;
constexpr uint16_t kModeOwnerRead = 0400;
constexpr uint16_t kModeSticky = 01000;
constexpr uint16_t kDefaultFileMode = 0644;
constexpr uint16_t kDefaultDirectoryMode = 0755;

enum class NodeKind {
	File,
	Directory,
};

struct File {
	std::string_view name;
	const uint8_t* data;
	uint32_t size;
	uint16_t mode;
	uint32_t uid;
	uint32_t gid;
	bool writable;
};

struct DirectoryEntry {
	std::string_view name;
	NodeKind kind;
	uint32_t size;
	uint16_t mode;
	uint32_t uid;
	uint32_t gid;
	bool writable;
};

struct Metadata {
	NodeKind kind;
	uint32_t size;
	uint16_t mode;
	uint32_t uid;
	uint32_t gid;
	bool writable;
};

using DirectoryVisitor = bool (*)(const DirectoryEntry& entry, void* context);

void initialize();
bool is_mounted();
std::string_view root_source();
uint32_t file_count();
uint32_t ram_file_count();
uint32_t ram_directory_count();
uint32_t ram_bytes();
const File* file_at(uint32_t index);
const File* find(std::string_view path);
bool write_file(std::string_view path, std::string_view contents);
bool append_file(std::string_view path, std::string_view contents);
bool copy_file(std::string_view source, std::string_view destination);
bool rename_file(std::string_view source, std::string_view destination);
bool remove_file(std::string_view path);
bool create_directory(std::string_view path);
bool remove_directory(std::string_view path);
bool chmod(std::string_view path, uint16_t mode);
bool chown(std::string_view path, uint32_t uid, uint32_t gid);
bool metadata(std::string_view path, Metadata& output);
bool directory_exists(std::string_view path);
bool list_directory(std::string_view path, DirectoryVisitor visitor, void* context);
}

