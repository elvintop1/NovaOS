# NovaOS

NovaOS is a tiny educational x86 operating-system starter written in freestanding C++.

It currently boots through GRUB using the Multiboot v1 header, enters a 32-bit kernel, and writes text directly to VGA text memory.

## Structure

- `boot/boot.S`: CPU entry point, Multiboot header, and kernel stack.
- `boot/interrupts.S`: GDT/IDT loading helpers and early exception stubs.
- `include/nova/*.hpp`: Kernel headers.
- `src/kernel.cpp`: Kernel entry and initialization flow.
- `src/terminal.cpp`: VGA text terminal.
- `src/memory.cpp`: Multiboot memory detection, physical frame bitmap, and kernel heap allocator.
- `src/paging.cpp`: 4 MiB identity paging setup.
- `src/cxx.cpp`: Minimal C++ runtime hooks for `new` and `delete`.
- `src/runtime.cpp`: C++ global constructor runner.
- `src/string.cpp`: Minimal `memcpy`, `memset`, `memmove`, `memcmp`, and `strlen`.
- `src/panic.cpp`: Kernel panic path.
- `src/cpu.cpp`: CPU halt and reboot helpers.
- `src/serial.cpp`: COM1 serial logging.
- `src/boot.cpp`: Captures Multiboot bootloader metadata.
- `src/initrd.cpp`: Parses the GRUB-loaded ustar initrd module.
- `src/vfs.cpp`: Read-only VFS facade mounted from initrd.
- `src/rtc.cpp`: CMOS RTC date/time reader.
- `src/gdt.cpp`: Global Descriptor Table setup.
- `src/idt.cpp`: Interrupt Descriptor Table setup, CPU exception handler, and IRQ dispatch.
- `src/pic.cpp`: Programmable Interrupt Controller setup.
- `src/timer.cpp`: Programmable Interval Timer driver.
- `src/keyboard.cpp`: Early PS/2 keyboard driver.
- `src/shell.cpp`: Tiny fixed-buffer kernel command shell.
- `linker.ld`: Places the kernel at 1 MiB and defines the ELF layout.
- `boot/grub/grub.cfg`: GRUB menu entry.
- `Makefile`: Builds the kernel, ISO image, and QEMU run target.

## Build on WSL/Linux

Use WSL/Linux for this project. Regular MinGW on Windows builds Windows executables, while a bootable kernel should be built as a freestanding ELF image.

Vietnamese guides:

- `docs/RUNNING.vi.md`: build, QEMU, VirtualBox, VMware.
- `docs/ARCHITECTURE.vi.md`: current kernel architecture and roadmap.

Install the required packages:

```sh
sudo apt update
sudo apt install build-essential g++-multilib grub-pc-bin xorriso qemu-system-x86
```

Then build and run:

```sh
make check-env
make iso
make run
```

From PowerShell inside this folder, you can run the same commands through WSL:

```powershell
wsl make iso
wsl make run
```

If `wsl make check-env` says `make: not found`, install the packages above inside WSL first.

## Build with Docker on Windows

If your WSL distro is not Ubuntu, use Docker Desktop:

```powershell
.\scripts\bootstrap.ps1
```

Or run the setup in separate steps:

```powershell
.\scripts\start-docker.ps1
.\scripts\setup-docker.ps1
.\scripts\build.ps1
```

To run on Windows, install QEMU once:

```powershell
.\scripts\install-qemu-windows.ps1
```

Then boot NovaOS:

```powershell
.\scripts\run.ps1
```

For serial logs:

```powershell
.\scripts\run.ps1 -Serial
```

To run headless inside Docker:

```powershell
docker run --rm -it -v "${PWD}:/work" -w /work novaos-toolchain make run-headless
```

To run a short boot smoke test:

```powershell
.\scripts\smoke.ps1
```

## Roadmap

1. Add 4 KiB page tables and virtual map/unmap APIs.
2. Add a higher-half kernel address layout.
3. Add writable ramfs and VFS directory traversal.
4. Add cooperative tasks, then preemptive scheduling.
5. Add user mode, syscalls, and process loading.
6. Add disk drivers and a persistent filesystem.

## Shell commands

After boot, type commands directly into the QEMU window:

- `help`: show available commands.
- `boot`: show Multiboot bootloader information.
- `cpu`: show CPUID vendor and feature bits.
- `sysinfo`: show CPU, RAM, paging, VFS, and uptime summary.
- `mem`: show Multiboot memory information and heap usage.
- `heap`: show dynamic allocator statistics.
- `heapcheck`: validate dynamic allocator metadata.
- `ls`: list entries in the VFS root.
- `ls docs`: list files under an initrd-backed VFS directory.
- `cat motd.txt`: print a file from the initrd-backed VFS.
- `stat motd.txt`: show file metadata.
- `stat docs`: show inferred directory metadata.
- `mounts`: show mounted filesystems.
- `frames`: show physical frame allocator status.
- `frame`: allocate one 4 KiB physical frame.
- `paging`: show paging status.
- `ticks`: show timer ticks since boot.
- `uptime`: show uptime in seconds.
- `time`: read CMOS RTC date/time.
- `clear`: clear the VGA terminal.
- `about`: print a short kernel description.
- `alloc`: allocate 64 bytes from the kernel heap.
- `alloc 256`: allocate 256 bytes from the kernel heap.
- `alloc 256 64`: allocate 256 bytes aligned to 64 bytes.
- `calloc 8 32`: allocate zeroed memory for 8 blocks of 32 bytes.
- `allocs`: list shell-tracked heap allocations.
- `realloc 1 512`: resize allocation id 1 to 512 bytes.
- `free`: free the latest shell allocation.
- `free 1`: free allocation id 1.
- `newtest 32`: allocate, fill, verify, and release a C++ dynamic array.
- `echo text`: print text back.
- `serial`: write a test message to COM1.
- `panic message`: test the panic path.
- `halt`: stop the CPU.
- `reboot`: restart through the keyboard controller.

## Running in QEMU

From WSL/Linux:

```sh
make iso
make run
```

This creates `build/novaos.iso` and boots it with:

```sh
qemu-system-i386 -cdrom build/novaos.iso
```

If you want more memory:

```sh
qemu-system-i386 -m 256M -cdrom build/novaos.iso
```

To see serial logs in the terminal:

```sh
make run-serial
```

To wait for a GDB connection on TCP port `1234`:

```sh
make run-debug
```

## Running in a virtual machine

Build the ISO first:

```sh
make iso
```

Then use `build/novaos.iso` as a virtual CD/DVD.

VirtualBox:

1. Create a new VM.
2. Type: `Other`.
3. Version: `Other/Unknown (32-bit)`.
4. Memory: `128 MB` or more.
5. Hard disk: not required yet.
6. Settings -> Storage -> Optical Drive -> choose `build/novaos.iso`.
7. Start the VM.

VMware:

1. Create a custom VM.
2. Guest OS: `Other`.
3. Version: `Other 32-bit`.
4. Disk: not required yet.
5. CD/DVD: choose `build/novaos.iso`.
6. Power on the VM.

Hyper-V is not recommended for this early 32-bit BIOS-style kernel. QEMU or VirtualBox is simpler.

## Using STL in the kernel

NovaOS has a small dynamic kernel heap with `new`/`delete`, C-style `malloc`/`calloc`/`realloc`/`free`, nothrow allocation, aligned allocation hooks, zeroed allocation, reallocation, and heap metadata validation. Shell commands such as `heap`, `heapcheck`, `allocs`, `alloc 256 64`, `calloc 8 32`, `realloc 1 512`, `free 1`, and `newtest 32` can be used to inspect it while booted.

NovaOS now uses freestanding-friendly STL pieces:

- `std::array` for fixed-size tables such as keyboard scancodes and shell commands.
- `std::string_view` for command parsing without dynamic allocation.

Avoid `std::vector`, `std::string`, streams, exceptions, and iostreams for now. The kernel heap can back explicit dynamic allocation, but these hosted-library pieces still need more runtime and libstdc++ policy work before they are a good default.

## About ETL

The Embedded Template Library is often used in kernels, firmware, and embedded C++ projects because it provides fixed-capacity containers without depending on the hosted C++ standard library.

That style is useful here too, but NovaOS starts with tiny local primitives first so the boot path stays easy to inspect. ETL can be vendored later for containers such as fixed vectors, queues, and strings once memory and build rules are stable.
