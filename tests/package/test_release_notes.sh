#!/bin/sh
# The text of a release (scripts/release-notes.sh, ADR 0054), from a small project written here: the
# script finds the changelog beside its own folder.
#
#   sh test_release_notes.sh <release-notes.sh>
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/scripts"
cp "$1" "$work/scripts/notes.sh"

set_project_version() {
    cat > "$work/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.25)
project(Test
    VERSION $1
)
EOF
}

cat > "$work/CHANGELOG.md" <<'EOF'
# Changelog

## [Unreleased]

## [1.2.0] - 2026-01-02

Two lines
of introduction.

### Added
- One: an entry
  on three
  lines.
- Two.

## [1.2.0-beta] - 2026-01-01

- Not in 1.2.0.

## [1.1.0] - 2025-12-31

- The last line
  of the file.
EOF
cat > "$work/expected" <<'EOF'

Two lines of introduction.

### Added
- One: an entry on three lines.
- Two.

EOF

fail() {
    echo "FAILED: $1"
    exit 1
}

set_project_version 1.2.0
sh "$work/scripts/notes.sh" v1.2.0 > "$work/notes" || fail "the project's version is refused"
diff "$work/expected" "$work/notes" || fail "another text than the section's, one line per entry"

if sh "$work/scripts/notes.sh" v1.1.0 > /dev/null 2>&1; then
    fail "a tag other than the project's version is accepted"
fi

set_project_version 1.1.0
sh "$work/scripts/notes.sh" v1.1.0 | grep -q '^- The last line of the file\.$' ||
    fail "the end of the last section is lost"

set_project_version 1.3.0
if sh "$work/scripts/notes.sh" v1.3.0 > /dev/null 2>&1; then
    fail "a version without a section in the changelog is accepted"
fi
