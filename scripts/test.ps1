param(
	[string]$ImageName = "quantos-toolchain",
	[int]$Seconds = 45,
	[switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")

if (-not $SkipBuild) {
	& "$PSScriptRoot\build.ps1" -ImageName $ImageName
	if ($LASTEXITCODE -ne 0) {
		exit $LASTEXITCODE
	}
}

Write-Host "[test] checking old project name"
$LegacyName = -join @([char]110, [char]111, [char]118, [char]97)
if (Get-Command rg -ErrorAction SilentlyContinue) {
	& rg -n -i $LegacyName "$Root"
	if ($LASTEXITCODE -eq 0) {
		throw "Found legacy project name."
	}
	if ($LASTEXITCODE -gt 1) {
		exit $LASTEXITCODE
	}
} else {
	$matches = Get-ChildItem -LiteralPath "$Root" -Recurse -File |
		Where-Object { $_.FullName -notlike "*\.git\*" -and $_.FullName -notlike "*\build\*" } |
		Select-String -Pattern $LegacyName -CaseSensitive:$false
	if ($matches) {
		$matches | ForEach-Object { Write-Host $_ }
		throw "Found legacy project name."
	}
}

Write-Host "[test] checking ELF and Multiboot headers"
docker run --rm -v "${Root}:/work" -w /work $ImageName sh -lc "readelf -h build/kernel.elf | sed -n '1,12p'; grub-file --is-x86-multiboot build/kernel.elf"
if ($LASTEXITCODE -ne 0) {
	exit $LASTEXITCODE
}

Write-Host "[test] booting QEMU and running kernel selftest"
$qemuScript = @'
set -e
LOG=/tmp/quantos-selftest-serial.log
rm -f "$LOG"

rm -rf build/selftest-iso
mkdir -p build/selftest-iso/boot/grub
cp build/kernel.elf build/selftest-iso/boot/kernel.elf
cp build/initrd.tar build/selftest-iso/boot/initrd.tar
cat > build/selftest-iso/boot/grub/grub.cfg <<'GRUBCFG'
set timeout=0
set default=0

menuentry "QuantOS selftest" {
	multiboot /boot/kernel.elf selftest
	module /boot/initrd.tar initrd
	boot
}
GRUBCFG
grub-mkrescue -o build/quantos-selftest.iso build/selftest-iso >/tmp/quantos-grub.log 2>&1

qemu-system-i386 \
	-m 128M \
	-cdrom build/quantos-selftest.iso \
	-boot d \
	-display none \
	-serial file:"$LOG" \
	-no-reboot &
qpid=$!

cleanup() {
	kill "$qpid" 2>/dev/null || true
	wait "$qpid" 2>/dev/null || true
}
trap cleanup EXIT

deadline=$((SECONDS + SELFTEST_TIMEOUT))
while [ "$SECONDS" -lt "$deadline" ]; do
	if [ -f "$LOG" ]; then
		if grep -q "SELFTEST PASS" "$LOG"; then
			cat "$LOG"
			exit 0
		fi
		if grep -q "SELFTEST FAIL" "$LOG" || grep -q "CPU exception" "$LOG"; then
			cat "$LOG"
			exit 1
		fi
	fi
	sleep 1
done

if [ -f "$LOG" ]; then
	cat "$LOG"
else
	echo "No serial log was written."
fi
echo "Timed out waiting for SELFTEST PASS"
exit 1
'@

docker run --rm -e SELFTEST_TIMEOUT=$Seconds -v "${Root}:/work" -w /work $ImageName bash -lc $qemuScript
exit $LASTEXITCODE
