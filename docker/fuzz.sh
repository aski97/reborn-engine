#!/bin/sh
# Inside the Linux container: builds the fuzzers and runs each for the seconds given, stopping at the
# first that finds something. Started by scripts/linux-build.ps1 and .sh, which mount /src,
# /src/build and /out.
set -eu

seconds=$1

cmake --preset fuzz -DREBORN_WARNINGS_AS_ERRORS=ON
cmake --build --preset fuzz

# What was found worth trying stays in the build volume, so each run goes on from the last one. The
# folders after the first are only read: the files to start from.
corpus=build/fuzz/corpus/png
mkdir -p "$corpus"

# 512 MB in one block: more than any image a file of 8 KiB can hold. Asking for more is a mistake.
status=0
./build/fuzz/bin/fuzz_png -max_total_time="$seconds" -max_len=8192 -rss_limit_mb=2048 \
    -malloc_limit_mb=512 -timeout=10 -print_final_stats=1 -artifact_prefix=/out/ \
    "$corpus" tests/assets/images games/seedling/assets/images || status=$?

# This is root: on a Linux host the files would be root's too.
chown -R "$(stat -c %u:%g /out)" /out
if [ "$status" != 0 ]; then
    echo "The fuzzer stopped: the file that did it is in build/linux-fuzz/"
fi
exit "$status"
