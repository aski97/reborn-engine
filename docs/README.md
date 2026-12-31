# Documentation

Each document has one reader and one job. What belongs to another is linked, not repeated.

| Document | For | Says |
|---|---|---|
| [`README.md`](../README.md) | Who arrives | What the engine is and does today, how to build and try it |
| [`architecture.md`](architecture.md) | Who wants the whole before the parts | How the engine is made, in three figures: around it, its layers, a frame |
| [`games/README.md`](../games/README.md) | Who makes a game | What a game is made of, its files and its layers |
| [`games/making-a-game.md`](../games/making-a-game.md) | Who starts a new game | In what order it is built, how each step is tried, what was done twice |
| `games/<name>/README.md` | Who plays, changes or drives that game | Its rules in full, its saves, commands and code |
| `games/<name>/package/README.txt` | The player | How to start and play it; plain text |
| [`features/`](features/README.md) | Who uses or changes a feature | **How it is**: an example, what it guarantees, its limits, its design, what each version brought |
| [`adr/`](adr/README.md) | Who asks why | **Why**: one decision per file, with the alternatives. Not edited once implemented. A game's own are in `games/<name>/adr/` |
| [`conventions.md`](conventions.md) | Who writes code | Names, comments, where a file goes |
| [`CLAUDE.md`](../CLAUDE.md) | LLM agents | The rules of the work, read at every session. What serves only at times is in `.claude/`: the rules for C code, the hooks |
| [`TODO.md`](../TODO.md), [`CHANGELOG.md`](../CHANGELOG.md) | Everyone | What comes next; what changed, version by version |

The architecture, the feature pages and the READMEs are brought up to date at each release. Until
then what is new is in the changelog's `[Unreleased]` and in the comments of the public headers.

The READMEs and `CLAUDE.md` do not cite single ADRs: they say how things are. The reasons are
reached from the feature pages, from the conventions and from the [index by subject](adr/README.md).

Diagrams use [Mermaid](https://mermaid.js.org/): plain text, diffable, rendered by GitHub. The
architecture's are SVG written by hand, because there a place has a meaning: what is above what,
what happens at the same time. They name layers, backends, threads and the order of a frame, never
files or internal functions, and change only with those.
