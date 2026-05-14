#include "nova/vfs.hpp"
#include "nova/initrd.hpp"

#include <array>

namespace nova::vfs {
namespace {
constexpr uint32_t kMaxFiles = 32;

std::array<File, kMaxFiles> files {};
uint32_t files_count = 0;
bool mounted = false;
std::string_view source = "none";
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
	if (path.size() > 0 && path[0] == '/') {
		path.remove_prefix(1);
	}

	for (uint32_t i = 0; i < files_count; ++i) {
		if (files[i].name == path) {
			return &files[i];
		}
	}
	return nullptr;
}
}

