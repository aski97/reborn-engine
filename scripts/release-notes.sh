#!/bin/sh
# Prints the changelog's section of a version, as the text of its GitHub release (ADR 0054).
#
#   scripts/release-notes.sh v0.4.0
#
# Fails when the project's version is another, or the changelog has no such section: something of the
# release is not ready, or not in this commit. Worth running before pushing the tag.
set -eu

if [ $# -ne 1 ]; then
    echo "Usage: $0 v<version>" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
version=${1#v}

# project(... VERSION x.y.z ...) is the only line of the form.
project=$(sed -n 's/^ *VERSION \([0-9][0-9.]*\)$/\1/p' "$root/CMakeLists.txt")
if [ "$version" != "$project" ]; then
    echo "error: the project's version is $project (CMakeLists.txt), not $version" >&2
    exit 1
fi

# A release's page keeps every line break, and the changelog is wrapped at 100 columns: a line
# that continues the one before is joined to it.
awk -v heading="## [$version]" '
    function print_text() { if (text != "") print text; text = "" }
    /^## \[/ { inside = index($0, heading) == 1; found = found || inside; next }
    !inside  { next }
    /^$/     { print_text(); print ""; next }
    /^#/ || /^ *- / { print_text(); text = $0; next }
    { sub(/^ +/, ""); text = text == "" ? $0 : text " " $0 }
    END {
        print_text()
        if (!found) {
            print "error: no section " heading " in CHANGELOG.md" > "/dev/stderr"
            exit 1
        }
    }
' "$root/CHANGELOG.md"
