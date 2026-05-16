param(
	[string]$ImageName = "quantos-toolchain",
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

& "$PSScriptRoot\start-docker.ps1"

$previous = $ErrorActionPreference
$ErrorActionPreference = "Continue"
docker image inspect $ImageName *> $null
$imageExists = $LASTEXITCODE -eq 0
$ErrorActionPreference = $previous

if (-not $imageExists) {
	& "$PSScriptRoot\setup-docker.ps1" -ImageName $ImageName
}

docker run --rm -v "${Root}:/work" -w /work $ImageName make clean iso
exit $LASTEXITCODE
