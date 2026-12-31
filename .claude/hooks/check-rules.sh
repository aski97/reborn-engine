#!/bin/sh
# When an agent ends its turn: checks the rules of the sources no compiler sees, and that what the
# documents name is there, if a file they are about has changed since the last commit. Exit code 2
# sends what is wrong back to the agent.
set -eu

# Already sent back once in this turn: stopping is allowed, or a rule it cannot satisfy would hold
# it forever.
if grep -q '"stop_hook_active" *: *true'; then
    exit 0
fi

cd "$(dirname "$0")/../.."

changed=$(git status --porcelain --untracked-files=all -- \
    '*.c' '*.h' '*.in' '*.vert' '*.frag' '*.glsl' '*CMakeLists.txt' '*.cmake' '*.sh' '*.ps1' \
    '*Dockerfile' '*.yml' '*.md' '*/tests/replay/session.txt')
if [ -z "$changed" ]; then
    exit 0
fi

all=''
for check in check_source_rules check_doc_names; do
    if ! broken=$(sh "tests/source/$check.sh" .); then
        # Nothing listed: the check itself failed, the files may be right. Only the user is told.
        if [ -z "$broken" ]; then
            echo "tests/source/$check.sh could not check the project" >&2
            exit 1
        fi
        all="$all$broken
"
    fi
done
if [ -n "$all" ]; then
    printf 'The rules of the project are broken (docs/conventions.md):\n%s' "$all" >&2
    exit 2
fi
