#!/bin/sh
# The check on what the documents name, on a small project written here: it must be silent on what is
# there and name each thing that is not. Without this, a check that finds nothing because its
# patterns are wrong would pass as well.
#
#   sh test_check_doc_names.sh <check_doc_names.sh>
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/engine/src/core" "$work/docs/adr" "$work/games/one/tests" "$work/build" \
    "$work/notes" "$work/.hidden" "$work/.claude/rules" "$work/scripts"

fail() {
    echo "FAILED: $1"
    exit 1
}

cat > "$work/engine/src/core/a.c" <<'END'
/* Uses rb_one_make, on
 * two lines, as RB_ONE_MAX says; my_thing is an example's. */
#define RB_ONE_MAX 3
int rb_one_make(void); /* and rb_one_* */
static const command table[] = {{RB_STRING("one.play"), RB_STRING("Plays")}};
END
echo 'function(reborn_add_one name)' > "$work/engine/CMakeLists.txt"
touch "$work/scripts/build.sh" "$work/games/one/tests/session.txt"
printf '/notes/\nlocal.md\n' > "$work/.gitignore"

cat > "$work/docs/good.md" <<'END'
`rb_one_make`, `RB_ONE_MAX`, `rb_one_*`, `rb_one_<verb>`, `reborn_add_one`, `my_thing`, carb_one.
[A file](../engine/src/core/a.c), [a folder](adr/), [a part](good.md#part), [the web](https://a.b/c).
`engine/src/core/a.c`, `core/a.c`, `a.c`, `scripts/build`, `tests/session.txt`, `docs/`.
`one.play`, `one.play 3`, `one.json`, `another.command`, `docs/<name>.md`.
```c
handlers[i](event); /* not a link */
```

## History
`rb_gone`, `docs/gone.md`
END
echo '`rb_gone`, `docs/gone.md`, [the page](../good.md)' > "$work/docs/adr/0001.md"
echo '`rb_gone`' > "$work/CHANGELOG.md"

# Not the project's: what is built, what .gitignore names, the tools' own folders.
for ignored in build/a.md notes/a.md docs/local.md .hidden/a.md; do
    echo '`rb_gone`' > "$work/$ignored"
done

sh "$1" "$work" > "$work/build/found" || fail "names that are there: $(cat "$work/build/found")"

cat > "$work/docs/bad.md" <<'END'
`rb_gone` and `RB_ONE_MIN`

`rb_two_*`, `rb_two_<verb>`
[A page](gone.md), [another](../../good.md)
`engine/src/gone.c`, `core/gone.h`
`one.stop`, `one.stop 3`
```c
rb_gone(); /* read here too */
```
[After it](gone.md)

## History
[A page](old.md)
END
echo '[A page](gone.md)' > "$work/docs/adr/0002.md"
echo '`rb_gone`' > "$work/.claude/rules/rule.md"
# Named in a comment only: that does not make it exist.
printf '/* As\n * rb_commented does. */\nint a;\n' > "$work/engine/src/core/b.h"

cat > "$work/build/expected" <<'END'
.claude/rules/rule.md:1: rb_gone is not in the code
docs/adr/0002.md:1: the link leads nowhere: gone.md
docs/bad.md:10: the link leads nowhere: gone.md
docs/bad.md:13: the link leads nowhere: old.md
docs/bad.md:1: RB_ONE_MIN is not in the code
docs/bad.md:1: rb_gone is not in the code
docs/bad.md:3: nothing in the code begins with rb_two_
docs/bad.md:3: nothing in the code begins with rb_two_
docs/bad.md:4: the link leads nowhere: ../../good.md
docs/bad.md:4: the link leads nowhere: gone.md
docs/bad.md:5: no engine/src/gone.c
docs/bad.md:5: no file ends with core/gone.h
docs/bad.md:6: no command one.stop
docs/bad.md:6: no command one.stop
docs/bad.md:8: rb_gone is not in the code
engine/src/core/b.h:2: rb_commented is not in the code
END

if sh "$1" "$work" > "$work/build/found"; then
    fail "names that are gone pass"
fi
LC_ALL=C sort "$work/build/found" | diff "$work/build/expected" - || fail "what the check reports"
