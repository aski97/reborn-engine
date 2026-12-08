<#
.SYNOPSIS
    Builds the games' Linux packages inside Docker, on Ubuntu 22.04 (see ADR 0050).
.DESCRIPTION
    A program built against a newer glibc does not start on an older one, so the packages are
    built on the oldest distribution we support. The archives land in build/linux-packages/.
.EXAMPLE
    ./scripts/linux-package.ps1          # build/linux-packages/blink-<version>-linux-x64.tar.gz...
    ./scripts/linux-package.ps1 -Shell   # interactive bash in the packaging container
#>
param([switch]$Shell)

# No $ErrorActionPreference = 'Stop': in Windows PowerShell 5.1 it can turn a
# native tool's stderr into a terminating error. Exit codes are checked instead.
$root   = Split-Path -Parent $PSScriptRoot
$image  = 'reborn-linux-package'
$volume = 'reborn-linux-package-build'
$out    = "$root/build/linux-packages"

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    Write-Host 'error: docker not found on PATH (is Docker Desktop installed and running?)'
    exit 1
}

# Cheap when nothing changed. The first build downloads the Vulkan SDK (about 350 MB).
docker build --quiet -f "$root/docker/linux-package.Dockerfile" -t $image "$root/docker" | Out-Null
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Sources read-only, build/ in a named volume of its own (not linux-build.ps1's: another
# toolchain), the archives copied out to build/linux-packages/.
New-Item -ItemType Directory -Force "$root/build" | Out-Null
New-Item -ItemType Directory -Force $out | Out-Null
$mounts = @('-v', "${root}:/src:ro", '-v', "${volume}:/src/build", '-v', "${out}:/out")

if ($Shell) {
    docker run --rm -it @mounts $image bash
    exit $LASTEXITCODE
}

# Only what goes into a package: the tests run in linux-build.ps1's container.
$steps = 'set -e; ' +
    'cmake --preset release -DREBORN_BUILD_TESTS=OFF -DREBORN_BUILD_SANDBOX=OFF -DREBORN_BUILD_TOOLS=OFF; ' +
    'cmake --build --preset release; ' +
    'rm -rf build/release/packages; ' +
    'cpack --preset release; ' +
    'cp build/release/packages/*.tar.gz /out/'
docker run --rm @mounts $image sh -c $steps
exit $LASTEXITCODE
