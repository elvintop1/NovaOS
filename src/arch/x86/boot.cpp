#include "quantos/boot.hpp"
#include "quantos/multiboot.hpp"

#include <stddef.h>

namespace quantos::boot {
namespace {
Info boot_info {};

size_t bounded_length(const char* text, size_t max_length)
{
	size_t length = 0;
	while (length < max_length && text[length] != '\0') {
		++length;
	}
	return length;
}
}

void initialize(uint32_t multiboot_magic, uint32_t multiboot_info_addr)
{
	boot_info = {};
	boot_info.magic = multiboot_magic;
	boot_info.multiboot_info_addr = multiboot_info_addr;

	if (multiboot_magic != multiboot::kBootloaderMagic || multiboot_info_addr == 0) {
		return;
	}

	const auto& mb = *reinterpret_cast<const multiboot::Info*>(multiboot_info_addr);
	boot_info.flags = mb.flags;
	boot_info.modules_count = mb.mods_count;
	boot_info.modules_addr = mb.mods_addr;
	boot_info.mmap_length = mb.mmap_length;
	boot_info.mmap_addr = mb.mmap_addr;
	boot_info.cmdline_addr = mb.cmdline;
}

const Info& info()
{
	return boot_info;
}

bool has_valid_multiboot()
{
	return boot_info.magic == multiboot::kBootloaderMagic && boot_info.multiboot_info_addr != 0;
}

std::string_view command_line()
{
	if (!has_valid_multiboot() || boot_info.cmdline_addr == 0 || (boot_info.flags & 0x4u) == 0) {
		return {};
	}

	const auto* text = reinterpret_cast<const char*>(boot_info.cmdline_addr);
	return {text, bounded_length(text, 512)};
}

bool has_argument(std::string_view argument)
{
	if (argument.empty()) {
		return false;
	}

	const std::string_view line = command_line();
	size_t index = 0;
	while (index < line.size()) {
		while (index < line.size() && line[index] == ' ') {
			++index;
		}

		const size_t start = index;
		while (index < line.size() && line[index] != ' ') {
			++index;
		}

		if (line.substr(start, index - start) == argument) {
			return true;
		}
	}
	return false;
}
}
