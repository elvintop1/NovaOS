#include "quantos/initrd.hpp"
#include "quantos/boot.hpp"
#include "quantos/multiboot.hpp"

#include <array>

namespace quantos::initrd {
namespace {
constexpr uint32_t kMaxFiles = 32;
constexpr uint32_t kTarBlockSize = 512;

struct [[gnu::packed]] TarHeader {
	char name[100];
	char mode[8];
	char uid[8];
	char gid[8];
	char size[12];
	char mtime[12];
	char checksum[8];
	char typeflag;
	char linkname[100];
	char magic[6];
	char version[2];
	char uname[32];
	char gname[32];
	char devmajor[8];
	char devminor[8];
	char prefix[155];
	char padding[12];
};

std::array<File, kMaxFiles> files {};
uint32_t files_count = 0;
bool available = false;

bool is_zero_block(const uint8_t* block)
{
	for (uint32_t i = 0; i < kTarBlockSize; ++i) {
		if (block[i] != 0) {
			return false;
		}
	}
	return true;
}

uint32_t parse_octal(const char* text, size_t length)
{
	uint32_t value = 0;
	for (size_t i = 0; i < length; ++i) {
		if (text[i] < '0' || text[i] > '7') {
			continue;
		}
		value = (value << 3) + static_cast<uint32_t>(text[i] - '0');
	}
	return value;
}

size_t bounded_length(const char* text, size_t max_length)
{
	size_t length = 0;
	while (length < max_length && text[length] != '\0') {
		++length;
	}
	return length;
}

std::string_view normalize_name(const TarHeader& header)
{
	const char* name = header.name;
	size_t length = bounded_length(header.name, sizeof(header.name));
	if (length >= 2 && name[0] == '.' && name[1] == '/') {
		name += 2;
		length -= 2;
	}
	return {name, length};
}

bool names_equal(std::string_view left, std::string_view right)
{
	if (left == right) {
		return true;
	}

	if (left.size() >= 2 && left[0] == '.' && left[1] == '/') {
		left.remove_prefix(2);
	}
	if (right.size() >= 1 && right[0] == '/') {
		right.remove_prefix(1);
	}

	return left == right;
}
}

void initialize()
{
	files_count = 0;
	available = false;

	if (!boot::has_valid_multiboot() || boot::info().modules_count == 0) {
		return;
	}

	const auto* modules = reinterpret_cast<const multiboot::Module*>(boot::info().modules_addr);
	const auto& module = modules[0];
	const auto* cursor = reinterpret_cast<const uint8_t*>(module.mod_start);
	const auto* end = reinterpret_cast<const uint8_t*>(module.mod_end);

	while (cursor + kTarBlockSize <= end && !is_zero_block(cursor)) {
		const auto& header = *reinterpret_cast<const TarHeader*>(cursor);
		const uint32_t size = parse_octal(header.size, sizeof(header.size));
		const bool regular_file = header.typeflag == '\0' || header.typeflag == '0';

		if (regular_file && files_count < files.size()) {
			files[files_count++] = File {
				normalize_name(header),
				cursor + kTarBlockSize,
				size,
			};
		}

		const uint32_t data_blocks = (size + kTarBlockSize - 1) / kTarBlockSize;
		cursor += kTarBlockSize + data_blocks * kTarBlockSize;
	}

	available = files_count > 0;
}

bool is_available()
{
	return available;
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
	for (uint32_t i = 0; i < files_count; ++i) {
		if (names_equal(files[i].name, path)) {
			return &files[i];
		}
	}
	return nullptr;
}
}

