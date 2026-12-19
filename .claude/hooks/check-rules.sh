#!/bin/sh
# When an agent ends its turn: checks the rules of the sources no compiler sees, if a file they are
# about has changed since the last commit. Exit code 2 sends what breaks them back to the agent.
set -eu

# Already sent back once in this turn: stopping is allowed, or a rule it cannot satisfy would hold
# it forever.
if grep -q '"stop_hook_active" *: *true'; then
    exit 0
fi

cd "$(dirname "$0")/../.."

changed=$(git status --porcelain --untracked-files=all -- \
    '*.c' '*.h' '*.in' '*.vert' '*.frag' '*.glsl' '*CMakeLists.txt' '*.cmake' '*.sh' '*.ps1' \
    '*Dockerfile' '*.yml' '*/tests/replay/session.txt')
if [ -z "$changed" ]; then
    exit 0
fi

if ! broken=$(sh tests/source/check_source_rules.sh .); then
    # Nothing listed: the check itself failed, the sources may be right. Only the user is told.
    if [ -z "$broken" ]; then
        echo 'tests/source/check_source_rules.sh could not check the sources' >&2
        exit 1
    fi
    printf 'The rules of the sources are broken (docs/conventions.md):\n%s\n' "$broken" >&2
    exit 2
fi
