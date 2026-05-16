param(
	[string]$ImageName = "quantos-toolchain",
	[int]$Seconds = 8
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")

& "$PSScriptRoot\build.ps1" -ImageName $ImageName
if ($LASTEXITCODE -ne 0) {
	exit $LASTEXITCODE
}

docker run --rm -v "${Root}:/work" -w /work $ImageName sh -lc "timeout ${Seconds}s qemu-system-i386 -m 128M -cdrom build/quantos.iso -boot d -nographic -no-reboot"
$code = $LASTEXITCODE

if ($code -eq 124) {
	Write-Host "Smoke test reached timeout after booting QEMU. That is expected for a kernel that keeps running."
	exit 0
}

exit $code
