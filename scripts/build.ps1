param(
	[string]$ImageName = "novaos-toolchain",
	[switch]$UseLocal,
	[switch]$UseWsl
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")

if ($UseLocal) {
	make -C $Root clean iso
	exit $LASTEXITCODE
}

if ($UseWsl) {
	$LinuxPath = (wsl wslpath -a "$Root").Trim()
	$EscapedPath = $LinuxPath.Replace("'", "'\''")
	wsl sh -lc "cd '$EscapedPath' && make clean iso"
	exit $LASTEXITCODE
}

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
	throw "Docker was not found. Run scripts/setup-docker.ps1 after installing Docker Desktop, or pass -UseWsl."
}

docker image inspect $ImageName *> $null
if ($LASTEXITCODE -ne 0) {
	& "$PSScriptRoot\setup-docker.ps1" -ImageName $ImageName
}

docker run --rm -v "${Root}:/work" -w /work $ImageName make clean iso
exit $LASTEXITCODE
