#!/bin/sh
# Inside the packaging container: builds the games' Linux packages (ADR 0050). Started by
# scripts/linux-package.ps1 and .sh, which mount /src, /src/build and /out.
set -eu

# Only what goes into a package: the tests run in the other container (build-and-test.sh).
cmake --preset release \
    -DREBORN_BUILD_TESTS=OFF -DREBORN_BUILD_SANDBOX=OFF -DREBORN_BUILD_TOOLS=OFF
cmake --build --preset release
rm -rf build/release/packages
cpack --preset release

cp build/release/packages/*.tar.gz /out/
# This is root: on a Linux host the files would be root's too.
chown "$(stat -c %u:%g /out)" /out/*.tar.gz
