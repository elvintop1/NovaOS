#include "nova/vfs.hpp"
#include "nova/initrd.hpp"

#include <array>
#include <stddef.h>

namespace nova::vfs {
namespace {
constexpr uint32_t kMaxFiles = 32;

std::array<File, kMaxFiles> files {};
uint32_t files_count = 0;
bool mounted = false;
std::string_view source = "none";

std::string_view normalize_path(std::string_view path)
{
	while (path.size() >= 2 && path[0] == '.' && path[1] == '/') {
		path.remove_prefix(2);
	}

	while (!path.empty() && path[0] == '/') {
		path.remove_prefix(1);
	}

	if (path == ".") {
		return {};
	}

	return path;
}

std::string_view normalize_directory_path(std::string_view path)
{
	path = normalize_path(path);
	while (!path.empty() && path[path.size() - 1] == '/') {
		path.remove_suffix(1);
	}
	return path;
}

bool starts_with(std::string_view text, std::string_view prefix)
{
	return text.size() >= prefix.size() && text.substr(0, prefix.size()) == prefix;
}

bool is_descendant_of(std::string_view file_name, std::string_view directory)
{
	if (directory.empty()) {
		return !file_name.empty();
	}

	return file_name.size() > directory.size()
		&& starts_with(file_name, directory)
		&& file_name[directory.size()] == '/';
}

std::string_view child_path(std::string_view file_name, std::string_view directory)
{
	if (directory.empty()) {
		return file_name;
	}

	return file_name.substr(directory.size() + 1);
}

size_t find_separator(std::string_view text)
{
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == '/') {
			return i;
		}
	}
	return text.size();
}
}

void initialize()
{
	files_count = 0;
	mounted = false;
	source = "none";

	if (!initrd::is_available()) {
		return;
	}

	for (uint32_t i = 0; i < initrd::file_count() && files_count < files.size(); ++i) {
		const initrd::File* file = initrd::file_at(i);
		if (file == nullptr) {
			continue;
		}

		files[files_count++] = File {
			file->name,
			file->data,
			file->size,
		};
	}

	mounted = files_count > 0;
	source = mounted ? "initrd" : "none";
}

bool is_mounted()
{
	return mounted;
}

std::string_view root_source()
{
	return source;
}

uint32_t file_count()
{
	return files_count;
}

const File* file_at(uint32_t index)
{
	if (index >= files_count) {
		return nullptr;
	}
	return &files[index];
}

const File* find(std::string_view path)
{
	path = normalize_path(path);

	for (uint32_t i = 0; i < files_count; ++i) {
		if (files[i].name == path) {
			return &files[i];
		}
	}
	return nullptr;
}

bool directory_exists(std::string_view path)
{
	path = normalize_directory_path(path);
	if (!mounted) {
		return false;
	}

	if (path.empty()) {
		return true;
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (is_descendant_of(files[i].name, path)) {
			return true;
		}
	}
	return false;
}

bool list_directory(std::string_view path, DirectoryVisitor visitor, void* context)
{
	path = normalize_directory_path(path);
	if (visitor == nullptr || !directory_exists(path)) {
		return false;
	}

	std::array<std::string_view, kMaxFiles> emitted {};
	uint32_t emitted_count = 0;

	for (uint32_t i = 0; i < files_count; ++i) {
		const File& file = files[i];
		if (!is_descendant_of(file.name, path)) {
			continue;
		}

		const std::string_view child = child_path(file.name, path);
		const size_t separator = find_separator(child);
		const std::string_view name = child.substr(0, separator);
		if (name.empty()) {
			continue;
		}

		bool already_emitted = false;
		for (uint32_t j = 0; j < emitted_count; ++j) {
			if (emitted[j] == name) {
				already_emitted = true;
				break;
			}
		}

		if (already_emitted) {
			continue;
		}

		if (emitted_count < emitted.size()) {
			emitted[emitted_count++] = name;
		}

		const NodeKind kind = separator == child.size() ? NodeKind::File : NodeKind::Directory;
		const uint32_t size = kind == NodeKind::File ? file.size : 0;
		if (!visitor(DirectoryEntry {name, kind, size}, context)) {
			return true;
		}
	}

	return true;
}
}

