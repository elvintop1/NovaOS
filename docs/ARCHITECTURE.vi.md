# Kien truc QuantOS hien tai

QuantOS la kernel C++ 32-bit boot bang GRUB Multiboot. Muc tieu cua codebase la hoc OS dev theo tung lop nho, doc duoc va debug duoc.

## Dong boot

1. GRUB load `kernel.elf`.
2. `boot/boot.S` tao stack va goi `kernel_main`.
3. `kernel_main` khoi tao runtime C++, terminal, serial, GDT, memory, paging, IDT, task manager, PIT timer, keyboard.
4. Neu GRUB truyen command line `selftest`, kernel chay in-kernel selftest va ghi ket qua ra COM1 serial.
5. Kernel bat interrupt bang `sti`.
6. Shell nhan input tu keyboard IRQ.

## Cac module chinh

- `boot/boot.S`: Multiboot header va entry point.
- `boot/interrupts.S`: nap GDT/IDT, ISR, IRQ, paging registers, flush TLB, va context switch stack.
- `src/gdt.cpp`: GDT voi kernel code/data segment.
- `src/idt.cpp`: IDT, ten exception, error code diagnostics, IRQ dispatch.
- `src/pic.cpp`: remap PIC va EOI.
- `src/timer.cpp`: PIT 100Hz.
- `src/task.cpp`: bang task co dinh, PID, trang thai, priority, kernel thread stack rieng, context switch hop tac, va scheduler co uu tien.
- `src/syscall.cpp`: ABI syscall som qua `int 0x80` cho cac dich vu kernel.
- `src/keyboard.cpp`: PS/2 keyboard, Shift, Caps Lock.
- `src/terminal.cpp`: VGA text terminal co scroll.
- `src/serial.cpp`: COM1 debug log.
- `src/memory.cpp`: Multiboot memory info, physical frame bitmap, kernel heap allocator co dynamic allocation metadata.
- `src/paging.cpp`: page table 4 KiB, identity paging, map/unmap trang ao, translate dia chi.
- `src/initrd.cpp`: parse ustar archive duoc GRUB nap nhu Multiboot module.
- `src/user.cpp`: bang account nho cho `root`, `user`, `guest` va session hien tai.
- `src/vfs.cpp`: VFS mount tu initrd voi ramfs overlay, file/thu muc RAM, mode bits Unix, owner uid/gid, devfs, va procfs dong chi-doc.
- `src/rtc.cpp`: doc ngay gio tu CMOS RTC.
- `src/runtime.cpp`: chay global constructors.
- `src/selftest.cpp`: bo regression test trong kernel cho boot, VFS, devfs, procfs, user, task, syscall.
- `src/cxx.cpp`: `new`, `delete`, `malloc`, `calloc`, `realloc`, `free`, aligned allocation, nothrow allocation, `__cxa_atexit`, `__cxa_pure_virtual`.
- `src/string.cpp`: libc memory/string primitives.
- `src/shell.cpp`: shell command table dung `std::array` va `std::string_view`.

## Memory

Memory hien co ba tang:

1. Multiboot basic memory info va memory map.
2. Physical frame allocator bang bitmap, moi frame 4 KiB.
3. Kernel heap free-list nam ngay sau kernel image, co split/coalesce block, metadata de free pointer can hang, zeroed allocation, reallocation, validation, va thong ke heap.

`paging.cpp` bat paging bang page table 4 KiB. Luc khoi dong kernel tao identity-map cho RAM dau tien de code hien tai van chay o cung dia chi ao/that, dong thoi cung cap API `map_page`, `unmap_page`, `translate`, va `is_mapped` de tien dan toi virtual memory manager that su.

IDT phan biet exception co/khong co error code. Page fault in them `cr2`, error code, va tom tat ly do nhu not-present/protection, read/write, user/supervisor de debug paging de hon.

## Task manager

`task.cpp` them mot lop process table va kernel thread de tien gan hon Linux/Windows:

- PID, priority, va trang thai `ready`, `running`, `sleep`, `stopped`.
- Moi task nen duoc cap stack kernel 8 KiB rieng tu heap.
- `boot/interrupts.S` co `quantos_context_switch` de luu/nap ESP va cac thanh ghi callee-saved.
- Main loop goi `task::yield()` sau moi lan thuc day tu `hlt`; task worker tu yield ve scheduler.
- PIT van lam accounting CPU tick, wake sleeper, va runtime limit.
- Demo workload `counter`, `clock`, `checksum`, va `io`.
- Lenh shell `ps`, `tasklist`, `top`, `sched`, `run`, `nice`, `renice`, `kill`, `taskkill`, `sleep`, va `reap`.

Day la context switch hop tac trong ring 0, chua phai process user-mode nhu Linux/Windows. Scheduler uu tien task co priority cao hon, va round-robin trong nhom bang priority. Buoc tiep theo hop ly la preemption trong timer IRQ, kernel thread stack canary/guard page, syscall, roi user-mode ring 3.

## Syscall ABI

QuantOS da co vector `int 0x80` trong IDT voi DPL 3 de san sang cho user mode sau nay. Stub assembly luu thanh ghi bang `pusha`, goi `syscall_handler`, roi tra ket qua qua `eax`.

Syscall hien co:

- `getpid`
- `uptime`
- `yield`
- `spawn`
- `kill`
- `sleep`
- `task_count`
- `reap`
- `getpriority`
- `setpriority`
- `getuid`
- `getgid`
- `login`

Shell co lenh `syscall` de test duong ABI nay ngay trong kernel mode, vi user-mode ring 3 chua duoc bat.

## Procfs

VFS hien expose `/proc` nhu mot pseudo filesystem chi-doc, giong cach Linux/BSD dua thong tin kernel ra thanh file dong. Cac file khong ton tai trong initrd hay ramfs; `vfs::find()` sinh noi dung moi moi lan doc:

- `/proc/version`: ten kernel, stage, ABI, scheduler.
- `/proc/uptime`: uptime tinh bang giay va PIT tick.
- `/proc/meminfo`: RAM, frame allocator, va heap allocator.
- `/proc/tasks`: bang PID, state, program, priority, CPU tick, work, event, name.
- `/proc/sched`: thong so scheduler, priority range, va context switch.
- `/proc/mounts`: mount summary, gom root, devfs, procfs.
- `/proc/filesystems`: initrd, ramfs, devfs, procfs.
- `/proc/users`: bang account built-in va session hien tai.

Shell co the dung truc tiep `ls /proc`, `cat /proc/tasks`, `cat /proc/meminfo`, hoac lenh ngan `proc tasks`. Cac alias `systeminfo`, `sysctl`, va `sw_vers` cho be mat dieu khien quen thuoc hon voi Windows/BSD/macOS.

## Devfs

QuantOS cung expose `/dev` nhu mot pseudo filesystem nho de tien gan hon Linux/macOS va ca device dac biet cua Windows:

- `/dev/null`: writable sink, tuong tu Unix `/dev/null`.
- `/dev/nul`: alias null theo tinh than Windows `NUL`.
- `/dev/zero`: read-only zero stream sample.
- `/dev/random`: read-only pseudo-random sample.
- `/dev/uptime`: uptime sample duoi dang device file.
- `/dev/console` va `/dev/tty`: writable VGA console endpoints.

Shell co the dung `ls /dev`, `devices`, `cat /dev/random`, `cat /dev/uptime`, `write /dev/console hello`, va `copy motd.txt /dev/null`.

## Selftest

Kernel co lenh `selftest` de chay regression test ngay trong QuantOS. Cac suite hien co:

- `boot`: memory, heap metadata, paging, mount co ban.
- `vfs`: ramfs mkdir/write/append/copy/rename/chmod/chown/remove.
- `devfs`: `/dev/null`, `/dev/nul`, `/dev/zero`, `/dev/random`, `/dev/uptime`, `/dev/console`.
- `procfs`: `/proc/version`, `/proc/filesystems`, `/proc/mounts`, `/proc/users`, `/proc/tasks`.
- `users`: login, uid/gid, private file permission, guest tmp.
- `tasks`: spawn, priority, kill, reap.
- `syscall`: `getpid`, `getuid`, `getgid`, `taskcount`, spawn/priority/kill/reap/login qua `int 0x80`.

`scripts/test.ps1` build ISO binh thuong, quet ten cu, kiem tra ELF32/Multiboot, tao ISO selftest rieng voi command line `selftest`, boot QEMU headless, va doi marker serial `SELFTEST PASS`. Lan them selftest nay da bat duoc mot bug that: root bypass permission tra sai bit mask, khien root khong doc/ghi dung nhu ky vong; bug do da duoc sua trong `vfs.cpp`.

## Multi-user va permissions

QuantOS co session user nho de mo phong lop bao mat cua cac OS lon:

- Account built-in: `root` uid 0, `user` uid 1000, `guest` uid 65534.
- Prompt hien user hien tai, vi du `root@QuantOS:/`.
- Ramfs node luu `mode`, `uid`, `gid`; file mac dinh `0644`, thu muc mac dinh `0755`.
- `root` duoc bypass permission; user thuong chi ghi duoc noi co write+execute permission nhu `/home/user` hoac `/tmp/guest`.
- Initrd va procfs la read-only mount; devfs co cac node dac biet, va `chmod`/`chown` chi doi ramfs node.
- Shell co `whoami`, `id`, `users`, `login`, `ls -l`, `chmod`, `chown`.

## Boot filesystem

GRUB nap `build/initrd.tar` bang lenh `module`. Kernel doc module dau tien, parse dinh dang ustar, roi mount thanh root qua `vfs.cpp`. Ben tren initrd co ramfs overlay ghi duoc, devfs cung cap `/dev`, va procfs cung cap `/proc` dong. VFS van suy luan thu muc initrd tu duong dan file, nen shell co the `ls /`, `ls docs`, `ls /dev`, `ls /proc`, va `stat docs`.

Shell hien co the chay:

- `heap`
- `heapcheck`
- `allocs`
- `calloc 8 32`
- `realloc 1 512`
- `newtest 32`
- `ps`
- `run demo`
- `top`
- `nice 2 20`
- `whoami`
- `id`
- `users`
- `login user`
- `syscall getpid`
- `syscall uid`
- `syscall login guest`
- `syscall spawn counter 2`
- `syscall priority 2`
- `syscall setpriority 2 20`
- `proc`
- `proc tasks`
- `cat /proc/meminfo`
- `systeminfo`
- `hostname`
- `sysctl -a`
- `sw_vers`
- `devices`
- `cat /dev/random`
- `cat /dev/uptime`
- `write /dev/console hello`
- `copy motd.txt /dev/null`
- `kill 2`
- `reap`
- `pwd`
- `cd /docs`
- `cd /home/user`
- `ls`
- `ls -l`
- `dir`
- `ls docs`
- `cat motd.txt`
- `type motd.txt`
- `cat docs/guide.txt`
- `stat motd.txt`
- `stat docs`
- `mounts`
- `chmod 700 home/user`
- `chown user home/user`
- `mkdir notes`
- `touch notes/today.txt`
- `write note.txt hello`
- `append note.txt world`
- `cp motd.txt note-copy.txt`
- `mv note-copy.txt renamed.txt`
- `rm note.txt`
- `del renamed.txt`
- `ramfs`

## STL

Heap dong da ho tro `new`/`delete`, C-style `malloc`/`calloc`/`realloc`/`free`, nothrow allocation, aligned allocation, zeroed allocation, reallocation, va metadata validation. Shell co `newtest` de exercise truc tiep `new[]`/`delete[]`. Kernel dang dung cac thanh phan STL freestanding nho:

- `std::array`
- `std::string_view`

Chua dung `std::vector`, `std::string`, `iostream`, exception, RTTI mac dinh vi cac phan nay van can runtime policy va libstdc++ phu hop voi kernel freestanding.

## Gioi han hien tai

- Chua co page fault recovery.
- VFS da co ramfs overlay ghi duoc, node thu muc RAM, owner uid/gid, mode bits, devfs, va procfs chi-doc; ACL va persistent permission metadata chua co.
- Da co kernel thread stack va context switch hop tac, chua co preemption that trong timer IRQ.
- Da co syscall ABI `int 0x80`, chua co user mode ring 3.
- Chua co driver dia.
- Chua co ELF loader rieng cho user program.

## Huong phat trien tiep

1. Page fault recovery.
2. Kernel virtual address higher-half.
3. Persistent filesystem, ACL-style permissions, va path security manh hon trong VFS.
4. Initrd co metadata, permissions, va symbolic links.
5. Preemptive scheduler va kernel thread guard page.
6. User mode ring 3, ELF loader, syscall policy, va disk driver.
