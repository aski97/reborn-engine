# Linux build environment: verifies that the engine builds and passes its tests on Linux, from any
# host with Docker, the CI's included. See docs/features/build-system.md.
#
#   docker build -f docker/linux.Dockerfile -t reborn-linux scripts
#
# The build context is scripts/ (not the repo root) so that `build/` and the
# sources are never sent to the daemon: sources are bind-mounted at run time.

FROM ubuntu:26.04

# The packages are the setup script's, the one a developer on Linux runs: a library missing from it
# fails here first. --llvm: the Clang major used on Windows, newer than Ubuntu's. No GPU: the
# renderer tests run on lavapipe, Mesa's Vulkan driver on the CPU. No sound server: audio runs on
# the null backend.
COPY setup.sh /tmp/setup.sh
RUN sh /tmp/setup.sh --llvm \
    && rm -rf /var/lib/apt/lists/* /tmp/setup.sh

# The display the window tests open on: Xvfb, an X server that draws in memory, and xauth, which
# xvfb-run needs. Not in setup.sh: a developer's desktop has a display.
RUN apt-get update \
    && apt-get install -y --no-install-recommends xvfb xauth \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
