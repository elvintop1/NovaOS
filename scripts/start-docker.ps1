param(
	[int]$TimeoutSeconds = 180
)

$ErrorActionPreference = "Stop"

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
	throw "Docker CLI was not found. Install Docker Desktop first."
}

function Test-DockerReady {
	$previous = $ErrorActionPreference
	$ErrorActionPreference = "Continue"
	docker info *> $null
	$exitCode = $LASTEXITCODE
	$ErrorActionPreference = $previous
	return $exitCode -eq 0
}

if (Test-DockerReady) {
	Write-Host "Docker daemon is already running."
	exit 0
}

$DockerDesktop = "C:\Program Files\Docker\Docker\Docker Desktop.exe"
if (-not (Test-Path $DockerDesktop)) {
	throw "Docker Desktop executable was not found at $DockerDesktop"
}

Start-Process -FilePath $DockerDesktop -WindowStyle Hidden

$Deadline = (Get-Date).AddSeconds($TimeoutSeconds)
while ((Get-Date) -lt $Deadline) {
	Start-Sleep -Seconds 3
	if (Test-DockerReady) {
		Write-Host "Docker daemon is running."
		exit 0
	}
}

throw "Docker Desktop did not become ready within $TimeoutSeconds seconds."
