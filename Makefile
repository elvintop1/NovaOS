ARCH := i386
BUILD_DIR := build
ISO_DIR := $(BUILD_DIR)/iso
KERNEL := $(BUILD_DIR)/kernel.elf
INITRD := $(BUILD_DIR)/initrd.tar
ISO := $(BUILD_DIR)/quantos.iso
QEMU := qemu-system-i386
QEMU_MEMORY ?= 128M
DOCKER_IMAGE ?= quantos-toolchain

CXX := g++
AS := g++

CXXFLAGS := -m32 -std=c++20 -ffreestanding -fno-builtin -fno-exceptions -fno-rtti \
	-fno-stack-protector -fno-pic -fno-pie -fno-use-cxa-atexit -fno-threadsafe-statics \
	-fno-unwind-tables -fno-asynchronous-unwind-tables -Wall -Wextra -O2
CXXFLAGS += -Iinclude
ASFLAGS := -m32 -ffreestanding -fno-pie -x assembler-with-cpp
LDFLAGS := -m32 -ffreestanding -nostdlib -no-pie -T linker.ld -Wl,--build-id=none
LIBS := -lgcc

CPP_SOURCES := $(shell find src -type f -name '*.cpp' 2>/dev/null)
ASM_SOURCES := $(wildcard boot/*.S)
OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CPP_SOURCES)) \
	$(patsubst boot/%.S,$(BUILD_DIR)/boot/%.o,$(ASM_SOURCES))

.PHONY: all iso run run-serial run-headless run-debug docker-image docker-iso docker-run clean check-env check-toolchain

all: $(KERNEL)

iso: $(ISO)

run: $(ISO)
	$(QEMU) -m $(QEMU_MEMORY) -cdrom $(ISO)

run-serial: $(ISO)
	$(QEMU) -m $(QEMU_MEMORY) -cdrom $(ISO) -serial stdio

run-headless: $(ISO)
	$(QEMU) -m $(QEMU_MEMORY) -cdrom $(ISO) -display none -serial stdio

run-debug: $(ISO)
	$(QEMU) -m $(QEMU_MEMORY) -cdrom $(ISO) -serial stdio -s -S

docker-image:
	docker build -t $(DOCKER_IMAGE) .

docker-iso:
	docker run --rm -v "$(CURDIR):/work" -w /work $(DOCKER_IMAGE) make iso

docker-run:
	docker run --rm -it -v "$(CURDIR):/work" -w /work $(DOCKER_IMAGE) make run-headless

check-env:
	@command -v $(CXX) >/dev/null || (echo "Missing g++"; exit 1)
	@$(MAKE) --no-print-directory check-toolchain
	@command -v tar >/dev/null || (echo "Missing tar"; exit 1)
	@command -v grub-mkrescue >/dev/null || (echo "Missing grub-mkrescue"; exit 1)
	@command -v xorriso >/dev/null || (echo "Missing xorriso"; exit 1)
	@command -v $(QEMU) >/dev/null || (echo "Missing $(QEMU)"; exit 1)
	@echo "Toolchain looks ready."

check-toolchain:
	@triple="$$( $(CXX) -dumpmachine 2>/dev/null || true )"; \
	case "$$triple" in \
		*mingw*|*cygwin*|*windows*) \
			echo "Unsupported compiler target: $$triple"; \
			echo "QuantOS must be built with a Linux/ELF freestanding toolchain."; \
			echo "From PowerShell, use: .\\scripts\\build.ps1"; \
			echo "Or use WSL/Linux: make iso"; \
			exit 1; \
			;; \
	esac

$(KERNEL): $(OBJECTS) linker.ld | check-toolchain
	$(CXX) $(LDFLAGS) -o $@ $(OBJECTS) $(LIBS)

$(INITRD): $(shell find initrd -type f 2>/dev/null)
	@mkdir -p $(BUILD_DIR)
	tar --format=ustar --owner=0 --group=0 --numeric-owner -C initrd -cf $(INITRD) .

$(BUILD_DIR)/%.o: %.cpp | check-toolchain
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/boot/%.o: boot/%.S | check-toolchain
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) -c $< -o $@

$(ISO): $(KERNEL) $(INITRD) boot/grub/grub.cfg
	@mkdir -p $(ISO_DIR)/boot/grub
	cp $(KERNEL) $(ISO_DIR)/boot/kernel.elf
	cp $(INITRD) $(ISO_DIR)/boot/initrd.tar
	cp boot/grub/grub.cfg $(ISO_DIR)/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(ISO_DIR)

clean:
	rm -rf $(BUILD_DIR)
