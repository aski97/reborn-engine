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
fuzz() {
    name=$1
    shift
    mkdir -p "build/fuzz/corpus/$name"
    # 512 MB in one block: more than any image a file of 8 KiB can hold. Asking for more is a mistake.
    ./build/fuzz/bin/fuzz_"$name" -max_total_time="$seconds" -max_len=8192 -rss_limit_mb=2048 \
        -malloc_limit_mb=512 -timeout=10 -print_final_stats=1 -artifact_prefix=/out/ \
        "build/fuzz/corpus/$name" "$@"
}

status=0
fuzz png tests/assets/images games/seedling/assets/images || status=$?
if [ "$status" = 0 ]; then
    fuzz qoa || status=$?
fi

# This is root: on a Linux host the files would be root's too.
chown -R "$(stat -c %u:%g /out)" /out
if [ "$status" != 0 ]; then
    echo "The fuzzer stopped: the file that did it is in build/linux-fuzz/"
fi
exit "$status"
