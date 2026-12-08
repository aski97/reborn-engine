# Linux packaging environment: builds the games' packages for players (ADR 0050).
#
#   docker build -f docker/linux-package.Dockerfile -t reborn-linux-package docker
#
# A program built against a newer glibc asks for its newer symbol versions, and an older glibc
# refuses to load it; the reverse works. So the packages are built on the oldest distribution we
# support: Ubuntu 22.04 (glibc 2.35). linux.Dockerfile stays on a recent Ubuntu for the tests.

FROM ubuntu:22.04

# Kept equal to linux.Dockerfile's, so that warnings match on every build.
ARG LLVM_VERSION=23
# The LunarG Vulkan SDK whose glslc compiles the shaders (22.04 has no glslc package).
ARG VULKAN_SDK_VERSION=1.4.363.1

# 22.04 ships CMake 3.22 (we need 3.25): Kitware's APT repository provides a current one.
# LLVM's APT repository provides the Clang we use, as in linux.Dockerfile.
# libvulkan-dev (1.3.204) brings the Vulkan headers; the loader is opened at run time
# (ADR 0013), so the package depends on the player's, not on this one. libx11-dev and
# libpulse-dev as in linux.Dockerfile. No GPU driver nor X server: packages are built here,
# not played.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates curl gnupg xz-utils \
        ninja-build libc6-dev binutils \
        libx11-dev libvulkan-dev libpulse-dev \
    && . /etc/os-release \
    && curl -fsSL https://apt.kitware.com/keys/kitware-archive-latest.asc \
        | gpg --dearmor -o /usr/share/keyrings/kitware.gpg \
    && echo "deb [signed-by=/usr/share/keyrings/kitware.gpg] https://apt.kitware.com/ubuntu/ ${VERSION_CODENAME} main" \
        > /etc/apt/sources.list.d/kitware.list \
    && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key \
        | gpg --dearmor -o /usr/share/keyrings/llvm.gpg \
    && echo "deb [signed-by=/usr/share/keyrings/llvm.gpg] https://apt.llvm.org/${VERSION_CODENAME}/ llvm-toolchain-${VERSION_CODENAME}-${LLVM_VERSION} main" \
        > /etc/apt/sources.list.d/llvm.list \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        cmake \
        clang-${LLVM_VERSION} \
    && apt-get purge -y --auto-remove curl gnupg \
    && rm -rf /var/lib/apt/lists/*

# The presets ask for plain `clang`; the LLVM packages only install clang-NN.
RUN ln -s /usr/bin/clang-${LLVM_VERSION} /usr/local/bin/clang

# glslc compiles the shaders, which end up inside the executable (ADR 0015). LunarG builds the
# SDK on Ubuntu 22.04 and its glslc carries shaderc inside: only that file is kept from the
# archive (about 350 MB downloaded once, when the image is built).
RUN apt-get update \
    && apt-get install -y --no-install-recommends curl \
    && curl -fsSL "https://sdk.lunarg.com/sdk/download/${VULKAN_SDK_VERSION}/linux/vulkan_sdk.tar.xz" \
        | tar -xJ -C /usr/local/bin --strip-components=3 --wildcards '*/x86_64/bin/glslc' \
    && apt-get purge -y --auto-remove curl \
    && rm -rf /var/lib/apt/lists/* \
    && glslc --version

WORKDIR /src
