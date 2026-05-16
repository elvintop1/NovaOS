param(
	[string]$ImageName = "quantos-toolchain"
)

$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
	throw "Docker was not found. Install Docker Desktop, then run this script again."
}

docker build -t $ImageName $Root
Write-Host "Docker toolchain image ready: $ImageName"

