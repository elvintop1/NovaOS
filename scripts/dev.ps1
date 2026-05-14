param(
	[int]$MemoryMb = 128,
	[switch]$Serial,
	[switch]$Debug
)

$ErrorActionPreference = "Stop"
& "$PSScriptRoot\build.ps1"
& "$PSScriptRoot\run.ps1" -MemoryMb $MemoryMb -Serial:$Serial -Debug:$Debug

