#!/usr/bin/env sh
set -eu

if ! command -v apt >/dev/null 2>&1; then
	echo "This script needs an apt-based WSL distro such as Ubuntu."
	exit 1
fi

sudo apt update
sudo apt install -y build-essential g++-multilib grub-pc-bin xorriso qemu-system-x86 gdb
make check-env

