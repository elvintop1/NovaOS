# Cach build va chay NovaOS

NovaOS la kernel C++ 32-bit boot bang GRUB/Multiboot. Cach de chay de nhat la dung WSL/Linux de build ISO, roi chay bang QEMU hoac gan ISO vao may ao.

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
build/novaos.iso
```

## 3. Chay bang QEMU

Trong WSL:

```sh
make run
```

Hoac chay truc tiep:

```sh
qemu-system-i386 -m 128M -cdrom build/novaos.iso
```

Neu muon xem serial log tren terminal:

```sh
make run-serial
```

Lenh nay tuong duong:

```sh
qemu-system-i386 -m 128M -cdrom build/novaos.iso -serial stdio
```

Chay headless trong Docker:

```powershell
docker run --rm -it -v "${PWD}:/work" -w /work novaos-toolchain make run-headless
```

Smoke test ngan:

```powershell
.\scripts\smoke.ps1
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
8. Gan file `build/novaos.iso` vao Optical Drive.
9. Start may ao.

## 5. Chay tren VMware

1. Build ISO bang `make iso`.
2. Tao VM moi theo che do custom.
3. Guest OS: `Other`.
4. Version: `Other 32-bit`.
5. Gan `build/novaos.iso` vao CD/DVD.
6. Power on VM.

## 6. Lenh trong NovaOS

Sau khi boot, go truc tiep vao cua so QEMU/VM:

```text
help
boot
cpu
sysinfo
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
frames
frame
paging
ticks
uptime
time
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
