#include "nova/boot.hpp"
#include "nova/multiboot.hpp"

namespace nova::boot {
namespace {
Info boot_info {};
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
}

const Info& info()
{
	return boot_info;
}

bool has_valid_multiboot()
{
	return boot_info.magic == multiboot::kBootloaderMagic && boot_info.multiboot_info_addr != 0;
}
}

