# 0066 — The engine is static only: no option to build it as a DLL

- **Status:** Accepted
- **Date:** 2026-12-16

## Context
[ADR 0002](0002-static-engine-library.md) chose a static library, and kept a CMake option,
`REBORN_SHARED`, to build a DLL: switching later would cost one flag. Nobody used it, and it broke
unseen: the games still linked, `reborn-cmd` and the engine's tests did not, as they call internal
functions, which a DLL does not export.

What a DLL would give, for this engine:
- **One copy for several programs:** each game ships alone, with its own.
- **A new engine under an old game:** refused at startup, as structs change between versions.
- **Code loaded while the program runs:** a game's code as a DLL, for hot reload or for an editor
  that opens any game. Engine and game code must then share one copy of the engine, or each would
  have its own globals (the logger's, for one). There are two ways: the engine as a DLL both use, or
  the engine inside the executable, which exports its functions to the game's DLL.

## Options
1. **Repair it** — who calls internal functions links a static copy, and the CI builds the variant;
   a second engine build to carry, for no user.
2. **Export the internal functions** — small; they become public in all but name.
3. **Remove the option** — one way to build; to be written again, a few lines, if hot reload or the
   editor choose it.

## Decision
**3.** The option, its branches in CMake and the import and export variants of `RB_API` go.
`RB_API` stays on every public function, empty: it says what is public, and either way of sharing the
engine needs that list. Which of the two ways is chosen with the feature that needs it.

The main decision of ADR 0002 stands: the engine is a static library.

## Consequences
- What is built is what is tested.
- A public function without `RB_API` is no longer found by a link that fails: with the feature that
  exports the functions, the link will find it again.
