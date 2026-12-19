#!/bin/sh
# After an agent writes a C file: formats it with .clang-format. The hook's input, JSON on one line,
# comes on stdin.
#
# Other files are left alone, templates (*.in) first of all: formatting breaks their @VAR@.
set -eu

# Read with sed: jq is not among the tools the project installs. In JSON a backslash is doubled, and
# only Windows paths have them.
file=$(sed -n 's/.*"file_path" *: *"\([^"]*\)".*/\1/p' | sed 's/\\\\/\//g')

case $file in
*.c | *.h) ;;
*) exit 0 ;;
esac

# Exit code 2 tells the agent, which otherwise counts on the file being formatted.
if ! command -v clang-format >/dev/null; then
    printf 'Not formatted, clang-format is not on PATH (README.md, Requirements): %s\n' "$file" >&2
    exit 2
fi

# No fallback: a file with no .clang-format above it, outside the project, stays as it is.
clang-format -i --style=file --fallback-style=none "$file"
