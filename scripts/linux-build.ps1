<#
.SYNOPSIS
    Builds and tests the engine on Linux inside Docker (see docs/features/build-system.md).
.EXAMPLE
    ./scripts/linux-build.ps1                          # debug preset: configure, build, ctest
    ./scripts/linux-build.ps1 debug release debug-asan
    ./scripts/linux-build.ps1 -Fuzz 60                 # the fuzzers, 60 seconds each
    ./scripts/linux-build.ps1 -Shell                   # interactive bash in the container
#>
# Only the presets go without a name: `release` must not end up in -Fuzz.
[CmdletBinding(PositionalBinding = $false)]
param(
    [switch]$Shell,
    [int]$Fuzz,
    [Parameter(ValueFromRemainingArguments)][string[]]$Presets
)

# No $ErrorActionPreference = 'Stop': in Windows PowerShell 5.1 it can turn a
# native tool's stderr into a terminating error. Exit codes are checked instead.
$root   = Split-Path -Parent $PSScriptRoot
$image  = if ($env:REBORN_LINUX_IMAGE) { $env:REBORN_LINUX_IMAGE } else { 'reborn-linux' }
$volume = 'reborn-linux-build'

# A missing command does not set $LASTEXITCODE: without this check the script
# would exit with the code of whatever native tool ran before it, often 0.
if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    Write-Host 'error: docker not found on PATH (is Docker Desktop installed and running?)'
    exit 1
}

# Cheap when nothing changed (every layer is cached), and keeps the image in
# sync with the Dockerfile and setup.sh without a separate step to remember.
# REBORN_LINUX_IMAGE names an image that is there already, used as it is: the CI's, from its cache.
if (-not $env:REBORN_LINUX_IMAGE) {
    docker build --quiet -f "$root/docker/linux.Dockerfile" -t $image "$root/scripts" | Out-Null
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

# Sources are read-only: the container can never touch the Windows tree. build/
# is a named volume, so the Windows build/ stays untouched and Linux rebuilds
# are incremental. Only what the replays gave is copied out, to
# build/linux-replay/.
$mounts = @('-v', "${root}:/src:ro", '-v', "${volume}:/src/build", '-v', "${root}/build/linux-replay:/out")

# Docker cannot create the volume's mount point inside a read-only mount, so
# build/ must already exist on the host (it is git-ignored; empty is fine).
New-Item -ItemType Directory -Force "$root/build/linux-replay" | Out-Null

if ($Shell) {
    docker run --rm -it @mounts $image bash
    exit $LASTEXITCODE
}

if ($Fuzz) {
    New-Item -ItemType Directory -Force "$root/build/linux-fuzz" | Out-Null
    docker run --rm -v "${root}:/src:ro" -v "${volume}:/src/build" -v "${root}/build/linux-fuzz:/out" `
        $image sh docker/fuzz.sh $Fuzz
    exit $LASTEXITCODE
}

if (-not $Presets) { $Presets = @('debug') }

# The sandbox runs on a Linux desktop, not here.
docker run --rm @mounts $image sh docker/build-and-test.sh @Presets
exit $LASTEXITCODE
