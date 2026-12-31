#!/bin/sh
# Makes the API reference from the public headers, with Doxygen: build/api-docs/html/index.html.
# Fails when Doxygen warns of something. The CI publishes it.
#
#   scripts/api-docs.sh        # on Windows from Git Bash, which has the awk it needs
#
# Doxygen: apt install doxygen, or winget install DimitriVanHeesch.Doxygen.
set -eu

cd "$(dirname "$0")/.."

if ! command -v doxygen >/dev/null; then
    echo 'error: doxygen is not on PATH' >&2
    exit 1
fi

version=$(sed -n 's/^ *VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -n 1)

# From nothing: a page of a header that is gone would stay.
rm -rf build/api-docs
mkdir -p build/api-docs
{
    cat docs/api/Doxyfile
    # The version in CMakeLists.txt is the last release until the next one is made.
    echo "PROJECT_NUMBER = \"in development, after $version\""
    for module in modules/*/include; do
        echo "INPUT += $module"
        echo "STRIP_FROM_INC_PATH += $module"
    done
} | doxygen -
echo "build/api-docs/html/index.html"
