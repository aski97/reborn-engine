#!/bin/sh
# Installs what building the engine needs on Ubuntu (24.04 or later) and Debian (12 or later):
# see ADR 0051 and the README's Requirements.
#
#   scripts/setup.sh           # what is missing, from the distribution's packages
#   scripts/setup.sh --llvm    # Clang from LLVM's own repository, apt.llvm.org, added to the system
#
# What is there already is left alone, so it can be run again. apt asks before installing.
# docker/linux.Dockerfile runs it too: the tests' container has what this script installs.
set -eu

# With --llvm. The Clang major used on Windows, so that warnings and sanitizers match on both
# (ADR 0005); docker/linux-package.Dockerfile and .github/workflows/ci.yml have the same.
llvm_version=23

# Below these the presets do not configure, or the compiler lacks a flag we use.
clang_min=17
cmake_min=3.25

# Headers and libraries. libc6-dev and binutils: the C library and the linker, which Clang only
# recommends. Xlib for the windows (ADR 0006), Vulkan's headers and loader (ADR 0013) with the
# validation layers, PulseAudio's headers (ADR 0036). mesa-vulkan-drivers: the drivers for AMD and
# Intel, and lavapipe, on the CPU, for the tests.
libraries='libc6-dev binutils libx11-dev libvulkan-dev vulkan-validationlayers
    mesa-vulkan-drivers libpulse-dev'

fail() {
    printf 'error: %s\n' "$1" >&2
    exit 1
}

# The first version number a tool prints; nothing when it is missing.
version_of() {
    "$1" --version 2>/dev/null | sed -n 's/^[^0-9]*\([0-9][0-9.]*\).*/\1/p' | head -n 1
}

# True when $1, a version, is there and is at least $2.
at_least() {
    [ -n "$1" ] && dpkg --compare-versions "$1" ge "$2"
}

is_installed() {
    [ "$(dpkg-query -W -f '${db:Status-Status}' "$1" 2>/dev/null)" = installed ]
}

# The version apt would install, without Debian's epoch ("1:18.0-59" is 18.0-59).
candidate_of() {
    apt-cache policy "$1" | sed -n -e 's/^  Candidate: //p' | sed -e 's/^(none)$//' -e 's/^[0-9]*://'
}

as_root() {
    if [ "$(id -u)" = 0 ]; then
        "$@"
    else
        command -v sudo >/dev/null || fail "installing needs root, and sudo is missing: run this as root"
        sudo "$@"
    fi
}

# Without a terminal (the container) nobody can answer apt's question.
apt_install() {
    if [ -t 0 ]; then
        as_root apt-get install --no-install-recommends "$@"
    else
        as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@"
    fi
}

use_llvm=no
case "${1:-}" in
    '') ;;
    --llvm) use_llvm=yes ;;
    *)
        printf 'Usage: %s [--llvm]\n' "$0" >&2
        exit 2
        ;;
esac

if ! command -v apt-get >/dev/null || ! command -v dpkg >/dev/null; then
    fail "this script knows apt only (Ubuntu, Debian). Install with your package manager:
  Clang $clang_min or later and its sanitizer runtime, CMake $cmake_min or later, Ninja, glslc,
  the Vulkan headers, loader, validation layers and driver (1.3 or later),
  the headers of Xlib and of PulseAudio"
fi

# ---------------------------------------------------------------------------
# What is missing
# ---------------------------------------------------------------------------
missing=
add_missing() {
    is_installed "$1" || missing="$missing $1"
}

for package in $libraries; do
    add_missing "$package"
done
# The tools count however they were installed: a newer CMake from elsewhere is as good.
at_least "$(version_of cmake)" "$cmake_min" || missing="$missing cmake"
command -v ninja >/dev/null || missing="$missing ninja-build"
command -v glslc >/dev/null || missing="$missing glslc"

clang_now=$(version_of clang)
clang_wanted=$clang_min
if [ "$use_llvm" = yes ]; then
    clang_wanted=$llvm_version
    add_missing "clang-$llvm_version"
    add_missing "libclang-rt-$llvm_version-dev"
elif at_least "$clang_now" "$clang_min"; then
    # debug-asan's runtime, matching the Clang that is there.
    runtime=libclang-rt-${clang_now%%.*}-dev
    if [ -n "$(candidate_of "$runtime")" ]; then
        add_missing "$runtime"
    fi
else
    missing="$missing clang libclang-rt-dev"
fi

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------
newer_release='use Ubuntu 24.04, Debian 12 or later'

# Stops when the distribution's package is missing or too old for us.
check_candidate() {
    candidate=$(candidate_of "$1")
    case "$1" in
        cmake) at_least "$candidate" "$cmake_min" ||
            fail "this distribution has CMake ${candidate:-none}, $cmake_min is needed: $newer_release" ;;
        clang) at_least "$candidate" "$clang_min" ||
            fail "this distribution has Clang ${candidate:-none}, $clang_min is needed. To install version
  $llvm_version from LLVM's repository, which is added to the system's: $0 --llvm" ;;
        *) [ -n "$candidate" ] || fail "this distribution has no package $1: $newer_release" ;;
    esac
}

if [ -n "$missing" ]; then
    echo "Missing:$missing"
    as_root apt-get update

    # Before touching the system: a distribution too old is refused as a whole. LLVM's packages
    # are looked for in its own repository, which is not there yet.
    for package in $missing; do
        case "$package" in
            "clang-$llvm_version" | "libclang-rt-$llvm_version-dev") ;;
            *) check_candidate "$package" ;;
        esac
    done

    if [ "$use_llvm" = yes ] && ! is_installed "clang-$llvm_version"; then
        # Derivatives (Mint) name the Ubuntu release they are built on.
        codename=$(. /etc/os-release && echo "${UBUNTU_CODENAME:-$VERSION_CODENAME}")
        apt_install ca-certificates curl
        suite=llvm-toolchain-$codename-$llvm_version
        # A source without this release would break every apt-get update from now on.
        curl -fsSL -o /dev/null "https://apt.llvm.org/$codename/dists/$suite/Release" ||
            fail "apt.llvm.org has no Clang $llvm_version for $codename"
        key=$(mktemp)
        curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key -o "$key"
        as_root install -D -m 644 "$key" /etc/apt/keyrings/apt.llvm.org.asc
        rm -f "$key"
        echo "deb [signed-by=/etc/apt/keyrings/apt.llvm.org.asc] https://apt.llvm.org/$codename/ $suite main" |
            as_root tee /etc/apt/sources.list.d/llvm.list >/dev/null
        as_root apt-get update
    fi
    # shellcheck disable=SC2086 # a list of names
    apt_install $missing
fi

# The presets ask for plain `clang`; LLVM's packages only install clang-NN. /usr/local/bin comes
# before the distribution's own.
if [ "$use_llvm" = yes ] && ! at_least "$(version_of clang)" "$llvm_version"; then
    [ ! -e /usr/local/bin/clang ] || fail "/usr/local/bin/clang is an older Clang: remove it and run this again"
    as_root ln -s "/usr/bin/clang-$llvm_version" /usr/local/bin/clang
fi

# ---------------------------------------------------------------------------
# Check: what the presets will find
# ---------------------------------------------------------------------------
at_least "$(version_of clang)" "$clang_wanted" || fail "clang $clang_wanted or later is not on PATH"
at_least "$(version_of cmake)" "$cmake_min" || fail "cmake $cmake_min or later is not on PATH"
command -v ninja >/dev/null || fail 'ninja is not on PATH'
command -v glslc >/dev/null || fail 'glslc is not on PATH'

echo "Ready: Clang $(version_of clang), CMake $(version_of cmake), Ninja $(version_of ninja). To build:"
echo '  cmake --preset debug && cmake --build --preset debug'
