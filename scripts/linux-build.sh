#!/bin/sh
# Builds and tests the engine on Linux inside Docker (see docs/features/build-system.md).
#
#   scripts/linux-build.sh                          # debug preset: configure, build, ctest
#   scripts/linux-build.sh debug release debug-asan
#   scripts/linux-build.sh --shell                  # interactive bash in the container
#
# Mirror of linux-build.ps1 for Linux/macOS hosts: keep the two in sync.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
image=${REBORN_LINUX_IMAGE:-reborn-linux}
volume=reborn-linux-build

# Cheap when nothing changed (every layer is cached), and keeps the image in
# sync with the Dockerfile and setup.sh without a separate step to remember.
# REBORN_LINUX_IMAGE names an image that is there already, used as it is: the CI's, from its cache.
if [ -z "${REBORN_LINUX_IMAGE:-}" ]; then
    docker build --quiet -f "$root/docker/linux.Dockerfile" -t "$image" "$root/scripts" >/dev/null
fi

# Sources are read-only: the container can never touch the host tree.
# build/ is a named volume, so the host build/ stays untouched and Linux
# rebuilds are incremental.
# Docker cannot create the volume's mount point inside a read-only mount, so
# build/ must already exist on the host (it is git-ignored; empty is fine).
mkdir -p "$root/build"

if [ "${1:-}" = "--shell" ]; then
    exec docker run --rm -it -v "$root:/src:ro" -v "$volume:/src/build" "$image" bash
fi

[ $# -eq 0 ] && set -- debug

# The tests open their windows on Xvfb, a display in memory. The sandbox runs on a Linux desktop.
# -noreset: an X server starts over when its last client leaves, and refuses who connects then.
# Warnings are errors: the compiler is the container's, the same for everyone.
# One container for all presets; `set -e` stops at the first failure, but not inside `a && b`.
exec docker run --rm -v "$root:/src:ro" -v "$volume:/src/build" "$image" sh -c \
    'set -e; for p in "$@"; do cmake --preset "$p" -DREBORN_WARNINGS_AS_ERRORS=ON; cmake --build --preset "$p"; xvfb-run -a -s -noreset ctest --preset "$p"; done' \
    sh "$@"
