# 0098 — Captures written by a thread while the game goes on

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
`screen.capture` encodes the image and writes the file on the main thread
([ADR 0024](0024-screen-capture-and-png.md)). At 1600x900 the game stands still for 87 ms in release,
five frames, up to a second in debug. Who drives a game at its own pace
([ADR 0097](0097-waiting-from-a-connection.md)) looks at it every second or two: each look is a
stutter, for the game and for who watches.

Memory is the main thread's (ADR 0033): the counters of each tag are plain numbers, and two threads
counting together would lose some. The encoder allocates 9.5 MB for such an image.

## Options
**A. When the command replies**
1. Once the file is there, the game going on meanwhile — the image can be opened at the reply, as
   today; the connection's other lines wait, as for `wait`.
2. At once — the connection stays free; whoever opens the image too early finds none, or the old one.

**B. From a script**
1. As today: the game waits for the file — the same steps at every run, which a replay compares.
2. As from a connection — one behavior; the steps between two lines depend on the disk.

**C. The encoder's memory**
1. Taken by the main thread, all before the thread starts — memory stays the main thread's; the encoder
   and the DEFLATE under it are split in two, sizes first.
2. Taken by the thread from the heap, the counters atomic — the encoder as it is, and the next thread
   that allocates finds it done; a few atomic additions for each allocation.

## Decision
**A1, B1, C2.**

- The frame is rendered and copied from the GPU inside the command, as before: the image is of the step
  in the reply, however late it comes.
- A thread for each capture, `capture`, on a copy of the pixels: captures are rare, and one at a time.
  No thread or no memory: the main thread does it, as before.
- The run waits for a capture still being written before it ends.
- **Memory:** only the counters change. `<reborn/core/memory.h>` still says main thread only: a game's
  threads are promised nothing until one needs it.
- `rb_image_write_png` is as it was: who calls it waits.

## Consequences
- Seedling at 1600x900 in release loses one frame at a capture instead of five: the longest is 34 ms.
  The reply comes 6 or 7 steps after the image's.
- The frame lost is the capture's own, with the wait for the GPU. Copying without that wait would
  need the pixels some frames later.
- A client that closes its side right after the line has its file, perhaps not its reply.
