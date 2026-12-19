#!/bin/sh
# Builds the games' Linux packages inside Docker, on Ubuntu 22.04 (see docs/features/packaging.md).
#
#   scripts/linux-package.sh            # build/linux-packages/blink-<version>-linux-x64.tar.gz...
#   scripts/linux-package.sh --shell    # interactive bash in the packaging container
#
# Mirror of linux-package.ps1 for Linux/macOS hosts: keep the two in sync.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
image=${REBORN_PACKAGE_IMAGE:-reborn-linux-package}
volume=reborn-linux-package-build
out="$root/build/linux-packages"

# Cheap when nothing changed. The first build downloads the Vulkan SDK (about 350 MB).
# REBORN_PACKAGE_IMAGE names an image that is there already, used as it is: the CI's, from its cache.
if [ -z "${REBORN_PACKAGE_IMAGE:-}" ]; then
    docker build --quiet -f "$root/docker/linux-package.Dockerfile" -t "$image" "$root/docker" >/dev/null
fi

# Sources read-only, build/ in a named volume of its own (not linux-build.sh's: another
# toolchain), the archives copied out to build/linux-packages/.
mkdir -p "$out"

if [ "${1:-}" = "--shell" ]; then
    exec docker run --rm -it -v "$root:/src:ro" -v "$volume:/src/build" -v "$out:/out" "$image" bash
fi

exec docker run --rm -v "$root:/src:ro" -v "$volume:/src/build" -v "$out:/out" "$image" \
    sh docker/build-packages.sh
