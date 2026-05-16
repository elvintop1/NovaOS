param(
	[int]$MemoryMb = 128,
	[switch]$Serial,
	[switch]$Debug
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")
$Iso = Join-Path $Root "build\quantos.iso"

if (-not (Test-Path $Iso)) {
	& "$PSScriptRoot\build.ps1"
}

$Qemu = Get-Command qemu-system-i386 -ErrorAction SilentlyContinue
if (-not $Qemu) {
	throw "qemu-system-i386 was not found on Windows PATH. Install QEMU for Windows or run inside Docker/WSL with 'make run'."
}

$args = @("-m", "${MemoryMb}M", "-cdrom", $Iso)
if ($Serial) {
	$args += @("-serial", "stdio")
}
if ($Debug) {
	$args += @("-s", "-S")
}

& $Qemu.Source @args

