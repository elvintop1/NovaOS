FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
	&& apt-get install -y --no-install-recommends \
		build-essential \
		g++-multilib \
		grub-pc-bin \
		xorriso \
		qemu-system-x86 \
		gdb \
		ca-certificates \
	&& rm -rf /var/lib/apt/lists/*

WORKDIR /work

