$ErrorActionPreference = "Stop"

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
	throw "winget was not found. Install QEMU manually from https://www.qemu.org/download/#windows"
}

winget install --id SoftwareFreedomConservancy.QEMU --source winget

