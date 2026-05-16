# Cach build va chay QuantOS

QuantOS la kernel C++ 32-bit boot bang GRUB/Multiboot. Cach de chay de nhat la dung WSL/Linux de build ISO, roi chay bang QEMU hoac gan ISO vao may ao.

## 1. Cai cong cu trong WSL

Mo Ubuntu/WSL va chay:

```sh
sudo apt update
sudo apt install build-essential g++-multilib grub-pc-bin xorriso qemu-system-x86
```

Neu WSL cua ban khong phai Ubuntu, dung Docker Desktop:

```powershell
.\scripts\bootstrap.ps1
```

Hoac chay tung buoc:

```powershell
.\scripts\start-docker.ps1
.\scripts\setup-docker.ps1
.\scripts\build.ps1
```

Kiem tra:

```sh
make check-env
```

Neu ban dang o PowerShell trong thu muc du an, chay qua WSL:

```powershell
wsl make check-env
```

## 2. Build ISO

Trong WSL:

```sh
make iso
```

Trong PowerShell:

```powershell
wsl make iso
```

File ISO se nam tai:

```text
build/quantos.iso
```

## 3. Chay bang QEMU

Trong WSL:

```sh
make run
```

Hoac chay truc tiep:

```sh
qemu-system-i386 -m 128M -cdrom build/quantos.iso
```

Neu muon xem serial log tren terminal:

```sh
make run-serial
```

Lenh nay tuong duong:

```sh
qemu-system-i386 -m 128M -cdrom build/quantos.iso -serial stdio
```

Chay headless trong Docker:

```powershell
docker run --rm -it -v "${PWD}:/work" -w /work quantos-toolchain make run-headless
```

Smoke test ngan:

```powershell
.\scripts\smoke.ps1
```

Full regression test: build ISO, quet ten cu, kiem tra ELF32/Multiboot, tao ISO selftest, boot QEMU headless, va doi `SELFTEST PASS` tren serial:

```powershell
.\scripts\test.ps1
```

Neu muon debug bang GDB:

```sh
make run-debug
```

QEMU se dung o lenh dau tien va mo cong GDB tai `localhost:1234`.

## 4. Chay tren VirtualBox

1. Build ISO bang `make iso`.
2. Mo VirtualBox va tao may ao moi.
3. Type: `Other`.
4. Version: `Other/Unknown (32-bit)`.
5. RAM: `128 MB` hoac cao hon.
6. Khong can tao hard disk o giai doan hien tai.
7. Vao `Settings -> Storage`.
8. Gan file `build/quantos.iso` vao Optical Drive.
9. Start may ao.

## 5. Chay tren VMware

1. Build ISO bang `make iso`.
2. Tao VM moi theo che do custom.
3. Guest OS: `Other`.
4. Version: `Other 32-bit`.
5. Gan `build/quantos.iso` vao CD/DVD.
6. Power on VM.

## 6. Lenh trong QuantOS

Sau khi boot, go truc tiep vao cua so QEMU/VM:

```text
help
selftest all
whoami
id
users
login user
caps
capcheck task-manage
capdrop log-write
capreset
audit
limits
limitset guest ram-bytes 256
pwd
cd /docs
cd /home/user
dir
ls -l
type guide.txt
cd /
boot
cpu
sysinfo
systeminfo
hostname
layout
sysctl -a
sw_vers
devices
dmesg
log info hello-from-kernel-log
ls /dev
cat /dev/random
cat /dev/uptime
cat /dev/audit
write /dev/kmsg hello-from-dev-kmsg
write /dev/console hello-from-devfs
copy motd.txt /dev/null
proc
proc tasks
ls /proc
cat /proc/kmsg
cat /proc/logstats
cat /proc/security
cat /proc/audit
cat /proc/limits
cat /proc/meminfo
cat /proc/tasks
cat /proc/users
ps
tasklist
run demo
top
sched
nice 2 20
renice 2 5
syscall getpid
syscall uptime
syscall uid
syscall gid
syscall login guest
syscall login root
syscall spawn counter 2
syscall taskcount
syscall priority 2
syscall setpriority 2 20
sleep 2 2
kill 2
taskkill /pid 3
reap
mem
heap
heapcheck
ls
ls docs
cat motd.txt
cat docs/guide.txt
stat motd.txt
stat docs
mounts
mkdir notes
chmod 700 notes
chown user notes
touch notes/today.txt
write note.txt hello
append note.txt world
cat note.txt
cp motd.txt notes/motd-copy.txt
copy motd.txt notes/motd-copy-2.txt
mv notes/motd-copy.txt notes/readme.txt
move notes/motd-copy-2.txt notes/readme-2.txt
rm note.txt
del notes/readme.txt
del notes/readme-2.txt
del notes/today.txt
rmdir notes
ramfs
frames
frame
paging
vaddr 0x100000
vmaptest
vaddr 0x40000000
vmap 0x40001000 <phys-frame-from-frame>
vunmap 0x40000000
ticks
uptime
time
date
alloc
alloc 256
alloc 256 64
calloc 8 32
allocs
realloc 1 512
free
free 1
newtest 32
serial
echo xin chao
clear
about
uname
ver
panic test
halt
reboot
```

## 7. Ghi chu ve STL

Kernel hien co heap dong nho cho `new`/`delete`, C-style `malloc`/`calloc`/`realloc`/`free`, cap phat nothrow, cap phat co alignment, zeroed allocation, reallocation, va kiem tra metadata. Trong shell co the dung `heap`, `heapcheck`, `allocs`, `alloc 256 64`, `calloc 8 32`, `realloc 1 512`, `free 1`, va `newtest 32` de quan sat.

Kernel hien dang dung cac phan STL an toan cho freestanding:

- `std::array`: bang co kich thuoc co dinh.
- `std::string_view`: xu ly chuoi khong cap phat dong.

Chua nen dung `std::vector`, `std::string`, `iostream` luc nay vi chung van can them runtime policy, exception/RTTI policy, va libstdc++ phu hop voi kernel.
