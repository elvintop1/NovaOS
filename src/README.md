# QuantOS Source Layout

The kernel source is grouped by subsystem so new work can land near the code it changes.

- `arch/x86`: x86-specific boot metadata, CPU helpers, descriptor tables, PIC, PIT, and RTC.
- `core`: kernel entry flow, panic handling, and the kernel event log.
- `drivers`: text-mode VGA terminal, COM1 serial, and PS/2 keyboard.
- `fs`: initrd parsing, VFS, ramfs overlay, devfs, and procfs.
- `lib`: freestanding C++ runtime hooks and libc-style memory/string primitives.
- `memory`: physical frame allocation, heap allocation, and paging.
- `process`: users, cooperative kernel tasks, scheduler, and syscall ABI.
- `security`: capability policy, audit state, and per-user resource limits.
- `shell`: interactive command surface.
- `test`: in-kernel regression suites.

The Makefile discovers `src/**/*.cpp` recursively. Prefer adding new implementation files inside the nearest subsystem directory instead of returning to a flat `src` root.
