param(
	[string]$ImageName = "novaos-toolchain"
)

$ErrorActionPreference = "Stop"

& "$PSScriptRoot\start-docker.ps1"
& "$PSScriptRoot\setup-docker.ps1" -ImageName $ImageName
& "$PSScriptRoot\build.ps1" -ImageName $ImageName

Write-Host ""
Write-Host "NovaOS environment is ready."
Write-Host "ISO: build\novaos.iso"
Write-Host "Run with: .\scripts\run.ps1"

