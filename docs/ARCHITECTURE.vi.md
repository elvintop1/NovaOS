# Kien truc NovaOS hien tai

NovaOS la kernel C++ 32-bit boot bang GRUB Multiboot. Muc tieu cua codebase la hoc OS dev theo tung lop nho, doc duoc va debug duoc.

## Dong boot

1. GRUB load `kernel.elf`.
2. `boot/boot.S` tao stack va goi `kernel_main`.
3. `kernel_main` khoi tao runtime C++, terminal, serial, GDT, memory, paging, IDT, PIT timer, keyboard.
4. Kernel bat interrupt bang `sti`.
5. Shell nhan input tu keyboard IRQ.

## Cac module chinh

- `boot/boot.S`: Multiboot header va entry point.
- `boot/interrupts.S`: nap GDT/IDT, ISR, IRQ, paging registers.
- `src/gdt.cpp`: GDT voi kernel code/data segment.
- `src/idt.cpp`: IDT, ten exception, IRQ dispatch.
- `src/pic.cpp`: remap PIC va EOI.
- `src/timer.cpp`: PIT 100Hz.
- `src/keyboard.cpp`: PS/2 keyboard, Shift, Caps Lock.
- `src/terminal.cpp`: VGA text terminal co scroll.
- `src/serial.cpp`: COM1 debug log.
- `src/memory.cpp`: Multiboot memory info, physical frame bitmap, kernel heap free-list.
- `src/paging.cpp`: 4 MiB identity paging.
- `src/initrd.cpp`: parse ustar archive duoc GRUB nap nhu Multiboot module.
- `src/vfs.cpp`: VFS read-only mount tu initrd.
- `src/rtc.cpp`: doc ngay gio tu CMOS RTC.
- `src/runtime.cpp`: chay global constructors.
- `src/cxx.cpp`: `new`, `delete`, `__cxa_atexit`, `__cxa_pure_virtual`.
- `src/string.cpp`: libc memory/string primitives.
- `src/shell.cpp`: shell command table dung `std::array` va `std::string_view`.

## Memory

Memory hien co ba tang:

1. Multiboot basic memory info va memory map.
2. Physical frame allocator bang bitmap, moi frame 4 KiB.
3. Kernel heap free-list nam ngay sau kernel image.

`paging.cpp` bat paging bang 4 MiB pages va identity-map vung RAM dau tien. Day la buoc dem; sau nay nen thay bang page table 4 KiB va virtual memory manager.

## Boot filesystem

GRUB nap `build/initrd.tar` bang lenh `module`. Kernel doc module dau tien, parse dinh dang ustar, roi mount thanh root read-only qua `vfs.cpp`.

Shell hien co the chay:

- `ls`
- `cat motd.txt`
- `cat docs/guide.txt`
- `stat motd.txt`
- `mounts`

## STL

Kernel dang dung cac thanh phan STL khong cap phat dong:

- `std::array`
- `std::string_view`

Chua dung `std::vector`, `std::string`, `iostream`, exception, RTTI. Muon dung cac phan nay can allocator/runtime day du hon va phai can than voi libstdc++ trong moi truong freestanding.

## Gioi han hien tai

- Chua co page fault recovery.
- VFS moi read-only va chua co thu muc dung nghia.
- Chua co process/task scheduler.
- Chua co user mode.
- Chua co driver dia.
- Chua co ELF loader rieng cho user program.

## Huong phat trien tiep

1. Page table 4 KiB va map/unmap virtual pages.
2. Kernel virtual address higher-half.
3. Writable ramfs va VFS directory traversal.
4. Initrd co metadata, permissions, va symbolic links.
5. Scheduler va syscall.
6. User mode ring 3.
