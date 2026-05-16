param(
	[string]$ImageName = "quantos-toolchain"
)

$ErrorActionPreference = "Stop"

& "$PSScriptRoot\start-docker.ps1"
& "$PSScriptRoot\setup-docker.ps1" -ImageName $ImageName
& "$PSScriptRoot\build.ps1" -ImageName $ImageName

Write-Host ""
Write-Host "QuantOS environment is ready."
Write-Host "ISO: build\quantos.iso"
Write-Host "Run with: .\scripts\run.ps1"

