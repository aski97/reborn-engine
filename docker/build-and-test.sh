#!/bin/sh
# Inside the Linux container: configures, builds and tests each preset given, stopping at the first
# that fails. Started by scripts/linux-build.ps1 and .sh, which mount /src, /src/build and /out.
set -eu

for preset in "$@"; do
    # Warnings are errors: the compiler is the container's, the same for everyone. The replays'
    # reference is what this container gives (ADR 0055).
    cmake --preset "$preset" -DREBORN_WARNINGS_AS_ERRORS=ON -DREBORN_REPLAY_TESTS=ON
    cmake --build --preset "$preset"

    # The tests open their windows on Xvfb, a display in memory. -noreset: an X server starts over
    # when its last client leaves, and refuses who connects then.
    status=0
    xvfb-run -a -s -noreset ctest --preset "$preset" || status=$?

    # What the replays gave, passed or not: to look at, or to become the new reference.
    rm -rf /out/*
    cp -R "build/$preset/replay/." /out/
    # This is root: on a Linux host the files would be root's too.
    chown -R "$(stat -c %u:%g /out)" /out
    if [ "$status" != 0 ]; then
        echo "Tests failed ($preset). What the games' replays gave is in build/linux-replay/"
        exit "$status"
    fi
done
