#!/bin/sh
# The versions of Clang and of the Vulkan SDK, each written where a different program reads it: the
# CI's Windows jobs, setup.sh, the packages' image. Apart, the same code would meet other warnings
# and other shaders on each system.
#
#   sh test_toolchain_versions.sh <project folder>
set -eu

ci=$1/.github/workflows/ci.yml
setup=$1/scripts/setup.sh
package=$1/docker/linux-package.Dockerfile

# read_version <file> <what comes before the number, a regular expression>
read_version() {
    version=$(sed -n "s/^ *$2\([0-9][0-9.]*\)$/\1/p" "$1")
    if [ -z "$version" ]; then
        echo "no version after \"$2\" in $1" >&2
        exit 1
    fi
    echo "$version"
}

failed=0
# same <what> <version> <version>
same() {
    if [ "$2" != "$3" ]; then
        echo "$1: $2 and $3" >&2
        failed=1
    fi
}

ci_llvm=$(read_version "$ci" 'LLVM_VERSION: ')
setup_llvm=$(read_version "$setup" 'llvm_version=')
package_llvm=$(read_version "$package" 'ARG LLVM_VERSION=')
ci_sdk=$(read_version "$ci" 'VULKAN_SDK_VERSION: ')
package_sdk=$(read_version "$package" 'ARG VULKAN_SDK_VERSION=')

# Linux takes the latest of a major from LLVM's repository: only the major is written there.
same "Clang, ci.yml and setup.sh" "${ci_llvm%%.*}" "$setup_llvm"
same "Clang, setup.sh and linux-package.Dockerfile" "$setup_llvm" "$package_llvm"
# The fourth number is the SDK's own revision on each system.
same "Vulkan SDK, ci.yml and linux-package.Dockerfile" "${ci_sdk%.*}" "${package_sdk%.*}"
exit "$failed"
