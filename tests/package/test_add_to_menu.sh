#!/bin/sh
# The add-to-menu.sh of a Linux package (ADR 0050), run as a player does, from a folder with a
# difficult name and with a data folder of the test's own.
#
#   test_add_to_menu.sh <the configured add-to-menu.sh> <game> <its name> <its comment>
#
# In shell, not C (ADR 0004): what is tested is a shell script and the file it writes.
set -u

script=$1
game=$2
name=$3
comment=$4
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export XDG_DATA_HOME="$work/data"
entry="$XDG_DATA_HOME/applications/reborn-$game.desktop"
failures=0

fail() {
    printf 'FAILED: %s\n' "$1" >&2
    failures=$((failures + 1))
}

expect_line() {
    grep -qxF -- "$1" "$entry" || fail "no line <$1> in: $(cat "$entry" 2>&1)"
}

# A copy of the script in a folder of that name: where a package was extracted.
extract_to() {
    mkdir -p "$work/$1" && cp "$script" "$work/$1/add-to-menu.sh"
}

# Every character with a meaning in a desktop entry or in its Exec key, the % apart.
extract_to 'My $Games "a\b" `x'
(cd / && sh "$work/My \$Games \"a\\b\" \`x/add-to-menu.sh" >/dev/null) || fail 'adding'
expect_line '[Desktop Entry]'
expect_line "Name=$name"
expect_line "Comment=$comment"
expect_line "Exec=\"$work/My \\\\\$Games \\\\\"a\\\\\\\\b\\\\\" \\\\\`x/$game\""
expect_line "Icon=$work/My \$Games \"a\\\\b\" \`x/$game.png"
expect_line "StartupWMClass=$game"

# Again from another folder, the game moved: the entry follows.
extract_to moved
sh "$work/moved/add-to-menu.sh" >/dev/null || fail 'adding again'
expect_line "Exec=\"$work/moved/$game\""
[ "$(grep -c '^Exec=' "$entry")" = 1 ] || fail 'one Exec line'

# What cannot work is refused, the entry left as it was.
extract_to '50%'
sh "$work/50%/add-to-menu.sh" >/dev/null 2>&1 && fail 'a folder with % must be refused'
sh "$work/moved/add-to-menu.sh" --bogus >/dev/null 2>&1 && fail 'an unknown option must be refused'
expect_line "Exec=\"$work/moved/$game\""

sh "$work/moved/add-to-menu.sh" --remove >/dev/null || fail 'removing'
[ ! -e "$entry" ] || fail 'the entry is still there'
sh "$work/moved/add-to-menu.sh" --remove >/dev/null || fail 'removing twice'

[ "$failures" = 0 ]
