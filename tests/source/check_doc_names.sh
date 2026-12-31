#!/bin/sh
# What the documents and the comments name is still there. One line for each name that is not,
# "<file>:<line>: <what>"; fails when there are any.
#
#   sh check_doc_names.sh <project folder>
#
# No list of names is kept here: what exists is read from the code each time, comments left out.
#
# - A name of the engine's (rb_, RB_, reborn_), in a document or in a comment, is in the code. One cut
#   short (`rb_ui_*`, `rb_test_<name>`) begins at least one that is.
# - A link to a file of the project leads to one, in every document.
# - Between backquotes, a path from the project's folder, and a source file by the end of its path
#   (`core/math.h`), are there; so is a command (`screen.capture`).
#
# A block of code has no links: `f[i](x)` in C looks like one.
#
# Only the links are read in the ADRs, the changelog, the roadmap and what follows "## History" in a
# page: they speak of what was and what will be. An example's own names begin with my_, not with rb_.
set -eu

cd "$1"

# The project's files: not what is built, what .gitignore names, nor the tools' hidden folders, but
# for the CI's and the agents' rules. Plain POSIX awk: the build container's is mawk, without gawk's
# additions.
find . \( -path ./build -o -name '.?*' ! -name .github ! -name .claude -type d \) -prune -o -type f -print |
    sed 's|^\./||' | LC_ALL=C sort | awk '
BEGIN {
    while ((getline line < ".gitignore") > 0) {
        if (line !~ /^#/ && line !~ /[*[]/ && line != "") {
            sub(/\r$/, "", line)
            ignored[++ignored_count] = line
        }
    }
    close(".gitignore")
}

# A pattern that opens with "/" starts at the project, any other anywhere; one that ends with "/" is
# a folder.
function is_ignored(file,    i, pattern) {
    if (file ~ /^\.claude\// && file !~ /^\.claude\/(rules|hooks|settings\.json)/) {
        return 1
    }
    for (i = 1; i <= ignored_count; i++) {
        pattern = ignored[i]
        if (pattern !~ /^\//) {
            pattern = "/" pattern
            if (index("/" file "/", pattern (pattern ~ /\/$/ ? "" : "/")) > 0) {
                return 1
            }
        } else if (index("/" file "/", pattern (pattern ~ /\/$/ ? "" : "/")) == 1) {
            return 1
        }
    }
    return 0
}

function report(line, what) {
    print path ":" line ": " what
    broken = 1
}

function is_source(file) {
    return file ~ /\.(c|h|in|vert|frag|glsl|cmake|sh|ps1|py|yml)$/ ||
           file ~ /(CMakeLists\.txt|CMakePresets\.json|Dockerfile)$/
}

function is_c(file) {
    return file ~ /\.(c|h|h\.in|vert|frag|glsl)$/
}

# A template, _<name>.md, has only parts to fill in.
function is_document(file) {
    return file ~ /\.md$/ && file !~ /(^|\/)(_[^\/]*|template\.md)$/
}

function is_history(file) {
    return file ~ /(^|\/)adr\// || file ~ /^(CHANGELOG|TODO)\.md$/
}

# The names in `text`: kept as known, or looked for. A letter before one makes it part of a word.
function names(text, line, looking,    before, name, after) {
    while (match(text, /(rb|RB|reborn)_[A-Za-z0-9_]*/)) {
        before = RSTART > 1 ? substr(text, RSTART - 1, 1) : " "
        name = substr(text, RSTART, RLENGTH)
        after = substr(text, RSTART + RLENGTH, 1)
        text = substr(text, RSTART + RLENGTH)
        if (before ~ /[A-Za-z0-9_]/) {
            continue
        }
        if (!looking) {
            known[name] = 1
        } else if (name ~ /_$/ || after ~ /[*<{]/) {
            if (!begins(name)) {
                report(line, "nothing in the code begins with " name)
            }
        } else if (!(name in known)) {
            report(line, name " is not in the code")
        }
    }
}

function begins(start,    name) {
    if (start in beginning) {
        return beginning[start]
    }
    beginning[start] = 0
    for (name in known) {
        if (index(name, start) == 1) {
            beginning[start] = 1
            break
        }
    }
    return beginning[start]
}

# The code of a C line without its comments, which go in `comment`. A comment that opens inside a
# string is not expected.
function split_comment(text,    code, at) {
    code = ""
    comment = ""
    while (text != "") {
        if (in_comment) {
            at = index(text, "*/")
            if (at == 0) {
                comment = comment " " text
                return code
            }
            comment = comment " " substr(text, 1, at - 1)
            text = substr(text, at + 2)
            in_comment = 0
        } else {
            at = index(text, "/*")
            if (at == 0) {
                return code " " text
            }
            code = code " " substr(text, 1, at - 1)
            text = substr(text, at + 2)
            in_comment = 1
        }
    }
    return code
}

function commands(text,    name, row) {
    # What opens a row of a table of commands, or is the field of one alone, says the groups.
    while (match(text, /(\{|\.name = )?RB_STRING\("[a-z0-9_]+\.[a-z0-9_]+"\)/)) {
        row = substr(text, RSTART, 1) != "R"
        name = substr(text, RSTART, RLENGTH)
        text = substr(text, RSTART + RLENGTH)
        sub(/^[^"]*"/, "", name)
        sub(/".*/, "", name)
        command[name] = 1
        sub(/\..*/, "", name)
        if (row) {
            group[name] = 1
        }
    }
}

function read_source(    text, code) {
    in_comment = 0
    while ((getline text < path) > 0) {
        if (is_c(path)) {
            code = split_comment(text)
            commands(code)
        } else {
            code = text ~ /^[ \t]*#/ ? "" : text
        }
        names(code, 0, 0)
    }
    close(path)
}

function read_comments(    line, text) {
    in_comment = 0
    line = 0
    while ((getline text < path) > 0) {
        line++
        split_comment(text)
        names(comment, line, 1)
    }
    close(path)
}

# `target` from the folder of the document, "." and ".." resolved.
function resolve(target,    parts, count, i, out, depth) {
    if (path ~ /\//) {
        out = path
        sub(/\/[^\/]*$/, "/", out)
        target = out target
    }
    count = split(target, parts, "/")
    depth = 0
    for (i = 1; i <= count; i++) {
        if (parts[i] == "..") {
            depth--
        } else if (parts[i] != "." && parts[i] != "") {
            stack[++depth] = parts[i]
        }
    }
    out = ""
    for (i = 1; i <= depth; i++) {
        out = out (i > 1 ? "/" : "") stack[i]
    }
    return out
}

function links(text, line,    target) {
    while (match(text, /\]\([^) ]+\)/)) {
        target = substr(text, RSTART + 2, RLENGTH - 3)
        text = substr(text, RSTART + RLENGTH)
        sub(/#.*/, "", target)
        if (target == "" || target ~ /^[a-z]+:/) {
            continue
        }
        if (!(resolve(target) in there)) {
            report(line, "the link leads nowhere: " target)
        }
    }
}

function quoted(text, line,    word, top) {
    while (match(text, /`[^`]+`/)) {
        word = substr(text, RSTART + 1, RLENGTH - 2)
        text = substr(text, RSTART + RLENGTH)
        sub(/^\.\//, "", word)
        sub(/\/$/, "", word)
        if (word ~ /[^A-Za-z0-9_.\/-]/) {
            # More than a name, or one with a part to fill in; a command with its arguments is read.
            sub(/ .*/, "", word)
            if (word !~ /^[a-z0-9_]+\.[a-z0-9_]+$/) {
                continue
            }
        }
        top = word
        sub(/\/.*/, "", top)
        if (word ~ /\// && (top in folder)) {
            # From the folder of a game too: `tests/replay/session.txt`.
            if (!(word in there) && !(word in ending) && !(word in stem)) {
                report(line, "no " word)
            }
        } else if (word ~ /^[^_].*\.(c|h|cmake|ps1|sh|py|md)$/) {
            if (!(word in ending) && !((word ".in") in ending)) {
                report(line, "no file ends with " word)
            }
        } else if (word ~ /^[a-z0-9_]+\.[a-z0-9_]+$/) {
            top = word
            sub(/\..*/, "", top)
            if ((top in group) && !(word in command) && word !~ /\.(json|jsonl|txt|png|exe)$/) {
                report(line, "no command " word)
            }
        }
    }
}

function read_document(    line, text, past, code) {
    line = 0
    past = is_history(path)
    while ((getline text < path) > 0) {
        line++
        if (text ~ /^ *```/) {
            code = !code
        }
        if (!code) {
            links(text, line)
        }
        if (text ~ /^## History/) {
            past = 1
        }
        if (past) {
            continue
        }
        names(text, line, 1)
        quoted(text, line)
    }
    close(path)
}

is_ignored($0) {
    next
}

{
    files[++file_count] = $0
    there[$0] = 1
    end = $0
    ending[end] = 1
    # A script named without saying of which system: `scripts/linux-build`.
    name = $0
    sub(/\.[^.\/]*$/, "", name)
    stem[name] = 1
    name = $0
    sub(/.*\//, "", name)
    names(name, 0, 0)
    while (sub(/^[^\/]*\//, "", end)) {
        ending[end] = 1
    }
    end = $0
    while (sub(/\/[^\/]*$/, "", end)) {
        there[end] = 1
    }
    if (end != $0) {
        folder[end] = 1
    }
}

END {
    for (i = 1; i <= file_count; i++) {
        path = files[i]
        # This file and its test name what they look for.
        if (is_source(path) && path !~ /^tests\/source\//) {
            read_source()
        }
    }
    for (i = 1; i <= file_count; i++) {
        path = files[i]
        if (is_document(path)) {
            read_document()
        } else if (is_c(path)) {
            read_comments()
        }
    }
    exit broken
}'
