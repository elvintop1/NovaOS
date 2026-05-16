# QuantOS

QuantOS is a tiny educational x86 operating-system starter written in freestanding C++.

It currently boots through GRUB using the Multiboot v1 header, enters a 32-bit kernel, and writes text directly to VGA text memory.

## Structure

- `boot/boot.S`: CPU entry point, Multiboot header, and kernel stack.
- `boot/interrupts.S`: GDT/IDT loading helpers, paging register helpers, TLB flush, context switch, and early exception stubs.
- `include/quantos/*.hpp`: Kernel headers.
- `src/arch/x86`: Multiboot metadata capture, CPU helpers, GDT, IDT, PIC, PIT, and RTC.
- `src/core`: Kernel entry, panic path, and kernel event log.
- `src/drivers`: VGA terminal, COM1 serial, and PS/2 keyboard.
- `src/fs`: Initrd parser, VFS, ramfs overlay, devfs, and procfs.
- `src/lib`: Freestanding C++ runtime hooks and libc string/memory primitives.
- `src/memory`: Physical frame allocator, kernel heap, and paging.
- `src/process`: User/session table, task scheduler, and `int 0x80` syscall ABI.
- `src/security`: Capability checks, session capability masks, security audit counters, and resource quotas.
- `src/shell`: Tiny fixed-buffer kernel command shell.
- `src/test`: In-kernel regression tests for boot, VFS, devfs, log, security, resource limits, procfs, users, tasks, and syscalls.
- `linker.ld`: Places the kernel at 1 MiB and defines the ELF layout.
- `boot/grub/grub.cfg`: GRUB menu entry.
- `Makefile`: Builds the kernel recursively from `src/**/*.cpp`, then creates the ISO and QEMU run targets.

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

Then boot QuantOS:

```powershell
.\scripts\run.ps1
```

For serial logs:

```powershell
.\scripts\run.ps1 -Serial
```

To run headless inside Docker:

```powershell
docker run --rm -it -v "${PWD}:/work" -w /work quantos-toolchain make run-headless
```

To run a short boot smoke test:

```powershell
.\scripts\smoke.ps1
```

To run the full automated test path, including legacy-name scan, ELF/Multiboot checks, a selftest ISO, QEMU boot, and 97 in-kernel checks:

```powershell
.\scripts\test.ps1
```

## Roadmap

1. Add page fault recovery paths.
2. Add a higher-half kernel address layout.
3. Add persistent filesystems, ACL-style permissions, and stronger path security.
4. Add timer-driven preemption on top of cooperative kernel threads.
5. Add ring-3 user mode and process loading on top of the syscall ABI.
6. Add disk drivers and a persistent filesystem.

## Shell commands

After boot, type commands directly into the QEMU window:

- `help`: show available commands.
- `selftest all`: run the in-kernel regression suite.
- `whoami`: show the current session user.
- `id`: show current uid/gid.
- `users`: list built-in accounts.
- `login user`: switch to the regular user session.
- `caps`: show base and effective security capabilities.
- `capcheck task-manage`: audit-check one capability.
- `capdrop log-write`: drop a capability from the current session.
- `capreset`: restore the current session's base capabilities.
- `audit`: show allow/deny audit counters and last decision.
- `limits`: show per-user ramfs/task resource usage and limits.
- `limitset guest ram-bytes 256`: change a local user's resource limit as root.
- `pwd`: show the current directory.
- `cd /docs`: change the current directory.
- `cd /home/user`: enter the regular user's home directory.
- `boot`: show Multiboot bootloader information.
- `cpu`: show CPUID vendor and feature bits.
- `sysinfo`: show CPU, RAM, paging, VFS, and uptime summary.
- `systeminfo`: Windows-style alias for `sysinfo`.
- `hostname`: print the QuantOS host name.
- `layout`: show the kernel source/module layout.
- `sysctl -a`: BSD/macOS-style kernel settings summary.
- `sw_vers`: macOS-style product version summary.
- `devices`: list devfs entries.
- `dmesg`: show the kernel event log.
- `log warn message`: write a kernel event log entry.
- `cat /dev/random`: print a random device sample.
- `cat /dev/uptime`: read uptime through devfs.
- `write /dev/kmsg hello`: write into the kernel event log through devfs.
- `cat /dev/audit`: read compact security audit state through devfs.
- `write /dev/console hello`: write through a console device.
- `copy motd.txt /dev/null`: discard output through a Unix/Windows-style null device.
- `proc`: list procfs entries.
- `cat /proc/kmsg`: read the kernel event log through procfs.
- `cat /proc/logstats`: read log counters through procfs.
- `cat /proc/security`: read current user capability state.
- `cat /proc/audit`: read security audit counters through procfs.
- `cat /proc/limits`: read current user resource quota state.
- `cat /proc/users`: print built-in accounts and the current session.
- `cat /proc/tasks`: print the dynamic task table through procfs.
- `cat /proc/meminfo`: print dynamic memory statistics through procfs.
- `ps`: list kernel tasks.
- `tasklist`: Windows-style alias for `ps`.
- `jobs`: shell-style alias for `ps`.
- `top`: show scheduler summary and task table.
- `sched`: show scheduler counters and priority range.
- `run counter`: start a background demo task.
- `run demo`: start several timed demo tasks.
- `nice 2 20`: raise or lower task priority.
- `renice 2 5`: alias for `nice`.
- `syscall getpid`: call the `int 0x80` syscall ABI.
- `syscall uptime`: read uptime through the syscall ABI.
- `syscall uid`: read current uid through the syscall ABI.
- `syscall login guest`: switch session user through the syscall ABI.
- `syscall spawn counter 2`: spawn a demo kernel thread through the syscall ABI.
- `syscall taskcount`: count tasks through the syscall ABI.
- `syscall priority 2`: read task priority through the syscall ABI.
- `syscall setpriority 2 20`: change task priority through the syscall ABI.
- `kill 2`: stop task PID 2.
- `taskkill /pid 2`: Windows-style task stop.
- `sleep 2 5`: pause task PID 2 for 5 seconds.
- `reap`: remove stopped tasks from the task table.
- `mem`: show Multiboot memory information and heap usage.
- `heap`: show dynamic allocator statistics.
- `heapcheck`: validate dynamic allocator metadata.
- `ls`: list entries in the VFS root.
- `ls -l`: list VFS entries with mode and owner.
- `ls docs`: list files under an initrd-backed VFS directory.
- `dir`: Windows-style alias for `ls`.
- `cat motd.txt`: print a file from the initrd-backed VFS.
- `type motd.txt`: Windows-style alias for `cat`.
- `stat motd.txt`: show file metadata.
- `stat docs`: show inferred directory metadata.
- `mounts`: show mounted filesystems.
- `chmod 600 note.txt`: change mode bits on a ramfs file or directory.
- `chown user note.txt`: change ramfs owner as root.
- `mkdir notes`: create an empty writable ramfs directory.
- `rmdir notes`: remove an empty writable ramfs directory.
- `touch note.txt`: create an empty writable ramfs file.
- `write note.txt hello`: create or overwrite a writable ramfs file.
- `append note.txt world`: append text to a ramfs file.
- `cp motd.txt note.txt`: copy a file into the writable ramfs overlay.
- `copy motd.txt note.txt`: Windows-style alias for `cp`.
- `mv note.txt notes/today.txt`: rename a writable ramfs file.
- `move note.txt notes/today.txt`: Windows-style alias for `mv`.
- `rm note.txt`: remove a ramfs file.
- `del note.txt`: Windows-style alias for `rm`.
- `ramfs`: show writable ramfs usage.
- `frames`: show physical frame allocator status.
- `frame`: allocate one 4 KiB physical frame.
- `paging`: show paging status.
- `vaddr 0x100000`: translate a virtual address to a physical address.
- `vmap 0x40000000 <phys-frame-from-frame>`: map a high virtual page to a physical frame.
- `vunmap 0x40000000`: unmap a high virtual page.
- `vmaptest`: allocate a physical frame, map it high, write through the virtual address, and verify paging.
- `ticks`: show timer ticks since boot.
- `uptime`: show uptime in seconds.
- `time`: read CMOS RTC date/time.
- `date`: alias for `time`.
- `clear`: clear the VGA terminal.
- `about`: print a short kernel description.
- `uname`: show the QuantOS kernel name.
- `ver`: print the initrd version file.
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

This creates `build/quantos.iso` and boots it with:

```sh
qemu-system-i386 -cdrom build/quantos.iso
```

If you want more memory:

```sh
qemu-system-i386 -m 256M -cdrom build/quantos.iso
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

Then use `build/quantos.iso` as a virtual CD/DVD.

VirtualBox:

1. Create a new VM.
2. Type: `Other`.
3. Version: `Other/Unknown (32-bit)`.
4. Memory: `128 MB` or more.
5. Hard disk: not required yet.
6. Settings -> Storage -> Optical Drive -> choose `build/quantos.iso`.
7. Start the VM.

VMware:

1. Create a custom VM.
2. Guest OS: `Other`.
3. Version: `Other 32-bit`.
4. Disk: not required yet.
5. CD/DVD: choose `build/quantos.iso`.
6. Power on the VM.

Hyper-V is not recommended for this early 32-bit BIOS-style kernel. QEMU or VirtualBox is simpler.

## Using STL in the kernel

QuantOS has a small dynamic kernel heap with `new`/`delete`, C-style `malloc`/`calloc`/`realloc`/`free`, nothrow allocation, aligned allocation hooks, zeroed allocation, reallocation, and heap metadata validation. Shell commands such as `heap`, `heapcheck`, `allocs`, `alloc 256 64`, `calloc 8 32`, `realloc 1 512`, `free 1`, and `newtest 32` can be used to inspect it while booted.

QuantOS now uses freestanding-friendly STL pieces:

- `std::array` for fixed-size tables such as keyboard scancodes and shell commands.
- `std::string_view` for command parsing without dynamic allocation.

Avoid `std::vector`, `std::string`, streams, exceptions, and iostreams for now. The kernel heap can back explicit dynamic allocation, but these hosted-library pieces still need more runtime and libstdc++ policy work before they are a good default.

## About ETL

The Embedded Template Library is often used in kernels, firmware, and embedded C++ projects because it provides fixed-capacity containers without depending on the hosted C++ standard library.

That style is useful here too, but QuantOS starts with tiny local primitives first so the boot path stays easy to inspect. ETL can be vendored later for containers such as fixed vectors, queues, and strings once memory and build rules are stable.
