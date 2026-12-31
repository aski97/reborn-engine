# 0095 — An API reference generated from the headers

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
Every public function has its contract in a comment, in the header (ADR 0056). Who works in the
repository reads it there. Who comes from outside, or wants to look through what the engine has, needs
pages with a search and links from a type to what uses it. Written by hand they would grow old; the
headers are read by the compiler and by everybody who changes them.

Tried on the 31 public headers, the engine's and the modules'. Two of our forms are invisible to the
generators, which read only `/** */`: the description that opens a header, with its example, and the
comments of fields and enum values.

## Options
**A. What makes the pages**
1. Doxygen — the custom for C: a page per header, a search, types linked. A program to install for who
   makes the pages, about 5 seconds a run. It loses the two forms above.
2. `clang-doc`, with the LLVM we have — nothing to install; all functions of all headers in one page,
   no openings, no macros.
3. A script of ours — the pages as we want them; a reader of C and a search to write and keep.

**B. The two forms it does not read**
1. The headers change to `/** @file */` and `/**< */` — no filter; every header touched, and marks
   that say nothing to who reads the source.
2. A filter that Doxygen runs on each header, about 40 lines of awk — the headers stay as they are;
   one more script, tied to the form of our comments, which a test must watch.

**C. Where the pages are**
1. In the repository — they grow old between two runs, and fill every diff.
2. A file to download from each CI run — nothing to set up; only who has a GitHub account finds it.
3. GitHub Pages, published by the CI — a public address, always the last push's; a setting of the
   repository to turn on, and a job with the permission to publish.

**D. When they are published**
1. At each push to `main` — always as the code on `main`, the one the repository shows.
2. At each release — as the last release, which has games' packages and no engine to download.

## Decision
**A1, B2, C3, D1.**

- `docs/api/` has Doxygen's settings, the filter and the first page; `scripts/api-docs.sh` makes the
  pages in `build/api-docs/`. A test on Linux watches the filter, without Doxygen.
- Only the reference: feature pages and ADRs are read on GitHub, linked from the first page.
- A warning of Doxygen's fails the job. On a pull request the pages are made and not published.
- Doxygen makes the pages and nothing else: neither the engine nor a game needs it to build. The CI
  takes Ubuntu's package.
- Only the job that publishes has the permissions to (`pages: write`, `id-token: write`), with
  GitHub's own actions pinned to a commit, as the others are.

## Consequences
- A public function is in the pages as soon as it is pushed, with no document to update.
- The filter knows the form of our comments: one written otherwise shows as plain text.
- The pages are public as the repository is. Turning Pages off takes them away.
