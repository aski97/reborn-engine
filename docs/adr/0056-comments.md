# 0056 — Comments: what they say, and in what form

- **Status:** Accepted
- **Changed by:** v0.4.0 (the games' READMEs cite no ADR: those of a game are reached from the index)
- **Date:** 2026-12-14

## Context
In C a signature is silent about what matters most to a caller: may a pointer be NULL, who frees the
memory, what is left after a failure. That contract lives only in the comment, and nothing says
when a part of it is missing. Our comments are mostly good, each file by its own habits:

- **The contract is prose:** parameters, errors and ownership wherever the sentence puts them.
- **Decisions are cited everywhere:** 684 lines of C name an ADR, 127 of them with the letter of an
  option (`ADR 0013, X2`), which means nothing without opening it.
- **No file says whose it is**, or under which license: only `LICENSE`, at the root.

What other projects do depends on who reads them. Redis, a program read by those who work on it,
writes prose; SDL, a library used by people who never open its sources, tags every parameter and
builds its wiki from them. We are both: `engine/include/` is a library, the rest is our workshop.

Measured on Clang 23: `-Wdocumentation` reports a `@param` naming no parameter and a `@return` on
a `void` function. It says nothing of a parameter left out, or of a function with no comment.

## Options
**A. Public functions**
1. Prose in plain comments, as today — reads well; no tool checks it, errors hide in a paragraph.
2. Doxygen in full, every parameter and return value tagged — a mechanical rule; half of it repeats
   the signature, and readers learn to skip it all, the important lines too.
3. Doxygen where it adds something to the signature — each part of the contract has its place,
   without noise; whether a tag adds something stays a judgment.

**B. ADRs cited in the code**
1. Anywhere, as today.
2. In a file's header, and where a choice looks like a mistake.
3. Never: a feature's page lists its ADRs — one path to the decisions, and ADRs can be reorganized
   without touching the code; the comment itself must carry the reason.

**C. The top of a file**
1. Nothing: `LICENSE` is enough — no noise; a file copied elsewhere does not say where it is from.
2. Two SPDX lines, copyright and license — the custom, short, readable by tools; the same lines in
   every file.
3. The whole license — about twenty lines a file.
4. `@author`, `@date` — they age; git knows better.

## Decision
**A3, B3, C2.**

```c
/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files: whole files read into memory and written in one step.
 *
 *   rb_file_write("notes.txt", text, strlen(text), NULL);   // NULL: every default
 *
 * Failures are logged and return false.
 */
```

```c
/**
 * Creates or replaces the file at `path` in one step: it is the old one whole
 * or the new one whole, never half written, even after a power cut.
 *
 * Slow, at times over 100 ms: not in the middle of play.
 *
 * @param path relative to the root; its folder must exist, except under the saves
 * @param desc NULL: every default
 * @return false (logged) when it cannot be written; the old file is untouched
 */
```

- **SPDX lines** first in every C file and shader: engine, games, sandbox, tests. The year is the
  one the file was created in. No other tag about authors, dates or versions.
- **A file's description**, a plain comment. Public header: what it is, an example, what holds for
  the whole file (errors, threads, memory). `.c`: a sentence, then only what concerns the
  implementation; it does not repeat the header.
- **Public functions and types**, `/** */`:
  - first what it does, for a reader who sees only the header;
  - `@param` and `@return`, in the signature's order, for what the signature does not say: NULL
    allowed, units, limits, who owns the memory, what a failure leaves. One sentence is enough when
    there is nothing of the kind;
  - the thread only when it is not the main one alone;
  - none at all on a type or an inline function whose name already says everything (`rb_vec2_add`);
    an `RB_API` function always has one;
  - macros called like functions (`RB_ALLOC_TYPE`) follow the same rules;
  - declarations with no blank line between them share the comment above the first;
  - fields and enum values keep a plain comment, beside or above.
- **Internal and `static` functions:** a plain comment, when the name is not enough.
- **Inside the code:** why (constraints, trade-offs, pitfalls), never what.
- **ADRs** are not cited in any code, build files and scripts included: the comment gives the
  reason in words, the feature's page leads to the decision.
- **Dividers** in files with several sections.
- **No TODOs:** they live in `TODO.md`.

The files that existed were brought to these rules in one pass, once names and shapes were final;
new ones follow them from the start.

## Consequences
- A caller finds the contract in one place, and editors show it at the call.
- `-Wdocumentation` joins the warnings: a parameter renamed without its comment stops the build.
- What Clang does not see (a public function with no comment, a file with no SPDX lines, an ADR
  cited) has a check of our own, `tests/source/check_source_rules.sh`.
- Removing a citation means making sure the reason is in the comment: a reading, not a replacement.
- From a line of code to its decision there is one more step: the feature's page. Each ADR must be
  reachable from a feature's page or a game's README.
