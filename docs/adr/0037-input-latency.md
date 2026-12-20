# 0037 — Input latency: input read after the frame's waits

- **Status:** Accepted
- **Changed by:** v0.4.0 (D2: the sandbox shows it in one hall with vsync, 5.1)
- **Date:** 2026-12-06

## Context
Playing Blink, what answers a click arrives late. A square drawn on the mouse lags behind the
system cursor, which the OS draws itself as the monitor reads the image, outside any game's
queue. Input latency is the time from an input to the frame that shows it.

The loop (ADR 0011) pumps the input in its steps, then calls `rb_renderer_begin_frame`, which waits
for the frame's fence and for a free swapchain image (ADR 0013), and only then renders. With FIFO
at 60 Hz and three images, when the CPU and GPU outpace the monitor:

```
t = 0 ms   the input of frame F is read (just after the previous frame's present)
t ≈ 15     vertical blank: an image comes free, the acquire returns; F is drawn (~2 ms), presented
           FIFO queue: [F-1, F]
t ≈ 32     vertical blank: F-1 on screen
t ≈ 48     vertical blank: F on screen
```

About three refresh periods, from two causes: the input ages while the loop waits, and the frame
queues behind one already finished.

Constraints:
- The result must hold on any hardware: no tuning for the development machine. Where a driver
  makes the loop wait differs (the acquire when the queue is full, the fence when the GPU is the
  bottleneck, the present on some drivers); present modes and extensions differ from driver to
  driver.
- Robustness first: a frame slower than the refresh must not cost more than it does today.
- Outside the engine's reach: the mouse, the OS, the compositor in windowed mode, the monitor.
  Drawing between steps with `alpha` shows the state up to a step behind (ADR 0011): the price of
  smooth motion, unchanged here.
- Without a measurement, any change is a guess.

## Options
**A. What the engine changes**
1. Read the input after the frame's waits — no wait left between reading and drawing: saves the
   wait wherever the driver puts it (up to a refresh, or a GPU frame); where the driver waits in
   the present, nothing changes. No case gets worse: the work per frame is the same, the queue
   still absorbs a slow frame.
2. Fewer swapchain images (one frame queued) — a refresh less; a frame slower than the refresh
   then repeats the previous one, at worst the frame rate halves: weaker machines and heavier
   games pay most. A trade-off, not an improvement.
3. MAILBOX — the newest frame replaces the queued one; frames nobody sees burn power, and not
   every surface offers it. It is "vsync off" without tearing, the run-time vsync task's ground.
4. Wait for the previous frame to be on screen before starting the next (`VK_KHR_present_wait`,
   as DXGI's waitable swapchain) — the queue short without losing the images' slack; an extension
   some drivers lack: two paths, one untestable where it is missing.
5. Just in time: after the wait, sleep until shortly before the next vertical blank, then read the
   input — a few ms; needs the blank's time and the frame's cost predicted, a wrong guess is a
   stutter.
6. Nothing.

**B. Where the wait moves**
1. `rb_renderer_begin_frame` called before the steps — no new API. The renderer sizes the
   swapchain from the last pump: a resize seen by this frame's pump is applied at the next begin,
   one frame of the old size.
2. A separate `rb_renderer_wait_frame` (fence and acquire) before the steps — one more public
   function; the same one-frame delay, since the size still comes from the pump.

**C. Measuring**
1. By eye only, in the sandbox — agents cannot see the system cursor.
2. The age of the newest input when the frame is handed over (from the last pump to the end of
   `render`), average and worst in the frame statistics (ADR 0025) — exact on any machine; it
   shows the wait an early read adds, not what happens after the present.
3. As 2, plus an estimate to the screen (queued frames × refresh period) — the queue's depth is
   the driver's and the compositor's: a guess presented as a number.

**D. Comparing**
1. No switch — the change is seen only against an older build.
2. A run-time switch back to the early read: `rb_app_set_input_sampling` with an enum (late, the
   default and zero; early), the `input.sampling [late|early]` command, a key in the sandbox — an
   `if` in the loop that exists for the comparison. An enum, not a bool: just in time (A5) would
   be a third value.

## Decision
- **A1**, always on. A4 waits in the backlog with the knob it brings (`max_queued_frames` in
  `rb_renderer_config`, DXGI's maximum frame latency, implemented by waiting for the present, never
  by removing images), for a game where the feel of direct control matters (Hollow, the Gallery's
  mouse look) or a measurement showing a queue that weighs. A2 is not a default; A3 belongs to the
  run-time vsync task; A5 stays a backlog idea after A4.
- **B1**: the order becomes commands, begin (the waits), steps (pump, events, update), render, end.
  A quit requested by a step after a successful begin still ends the frame. Minimized or without
  a swapchain, the steps run as today.
- **C2**: `input_age_avg_ms` and `input_age_max_ms` in `rb_app_frame_stats`, over rendered frames,
  in the `stats` command and the sandbox's overlay.
- **D2**. The sandbox's latency hall (area *system*): a square drawn on the mouse every frame next
  to the system cursor, the sampling in use and the input age; I switches late and early.

## Consequences
- Every game gets the shorter latency without a change; its updates now run right after the
  vertical blank instead of before the wait.
- After a resize the frame drawn by the pump that saw it still uses the old swapchain size.
- Blink's latency grace (ADR blink-0001, 50 ms) compensates the old latency: whether it shrinks, and
  by how much, is decided after measuring.
- Under Xvfb and WSLg FIFO does not wait for a monitor (lavapipe): the gain shows only on a real
  display; there the input age measures the switch.
