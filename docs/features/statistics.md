# Statistics

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-27) |
| **Updated** | v0.4.0 (2026-12-16) |
| **Code** | `engine/src/app/frame_stats.c`, `engine/src/app/app.c` (loop), `engine/src/app/app_stats.c`, `engine/src/renderer/renderer.c` (`rb_renderer_get_info`), `engine/src/core/os/*/…_memory.c` (`rb_process_get_memory`), `sandbox/src/hud.c` (overlay) |
| **ADRs** | [0025](../adr/0025-frame-statistics.md), [0012](../adr/0012-allocation-tracking.md), [0037](../adr/0037-input-latency.md), [0039](../adr/0039-vsync-at-run-time.md) |

## Summary
How the running game is doing: frame times, where the time goes, what the renderer runs on and
how much memory is used, as numbers games read and commands report. The sandbox shows them in an
overlay.

## Spec
- **Frame statistics** (`rb_app_get_frame_stats`): the loop's last window of about a second,
  published once per window, zero before the first closes. A frame is a loop iteration, rendered
  or not.
  - `fps`, `steps_per_second`, `frames`, `steps`, `seconds`.
  - Frame time, from a frame's start to the next one's (waits included): average, 99th
    percentile (`frame_p99_ms`, the "1% low"), maximum.
  - Work: the frame minus its waits (`rb_renderer_begin_frame`: fence and swapchain image; the
    frame cap's sleep). Commands, steps, render, submit and present. Average and maximum.
  - Update (every step of the frame: pump, events, update) and render (the game's callback):
    average and maximum per frame.
  - Input age (`input_age_avg_ms`, `input_age_max_ms`, ADR 0037): over the rendered frames, from
    the last pump to the end of render, the age of the newest input a frame shows when it is
    handed to the screen. Exact on any machine; what follows the present (the queue, the
    compositor, the monitor) is not in it. Read late, it is about the render's time; read early,
    the frame's waits add to it (a refresh period with vsync).
  - The percentile comes from a histogram of 0.1 ms buckets up to 100 ms, capped by the exact
    maximum; below 100 frames it is the maximum; above 100 ms, the maximum.
- **Renderer info** (`rb_renderer_get_info`): the backend, GPU name and type, present mode in use
  (`FIFO`, `MAILBOX`, `IMMEDIATE`, `FIFO_RELAXED`, `other`, `none` without a swapchain), vsync as
  last asked for, swapchain size and image count (0 without a swapchain). Read from the current state.
- **Process memory** (`rb_process_get_memory`): resident bytes and their peak, as the OS counts
  them (Win32 working set; Linux `VmRSS`, `VmHWM`). False when the OS does not tell.
- **Commands:** `stats`, `memory.stats`, `renderer.info` ([commands.md](commands.md)).
- **What a frame costs:** with vsync on, frames last a refresh period whatever they cost;
  `renderer.vsync off` (ADR 0039) lets the loop run free without a restart, and `stats` then
  shows the engine's own times.
- **Every build:** a few clock reads and one counter per frame.
- **Not yet:** GPU time (timestamp queries) and GPU memory; an overlay any game can turn on;
  timed scopes per subsystem (the profiler).

## Design
```mermaid
flowchart LR
    L["app_loop<br/>clock reads around steps,<br/>begin_frame, render, sleep"] -- "rb_frame_sample" --> FS["frame_stats.c<br/>sums, maxima, histogram"]
    FS -- "every second" --> P["published<br/>rb_app_frame_stats"]
    P --> G["rb_app_get_frame_stats"]
    P --> C["stats command"]
    R["renderer state"] --> RI["rb_renderer_get_info"]
    OS["OS"] --> PM["rb_process_get_memory"]
```
- `frame_stats.c` is pure arithmetic on times passed in: tests use made-up clocks.
- The histogram (4 KiB) lives in `rb_app`; nothing is allocated.
- Memory per tag comes from `rb_memory_get_stats` (ADR 0012); the arenas' `pos`, `peak`,
  `committed` and `reserved` are their public fields.

## API
```c
rb_app_frame_stats frame = rb_app_get_frame_stats(app);
if (frame.frames > 0) {
    /* 60 fps: 16.7 ms a frame, 0.9 of them working, the rest waiting for vsync */
    RB_LOG_INFO("%.0f fps, %.1f ms (1%% %.1f), work %.2f ms", frame.fps, frame.frame_avg_ms,
                frame.frame_p99_ms, frame.work_avg_ms);
}
rb_renderer_info info = rb_renderer_get_info(rb_app_get_renderer(app)); /* "FIFO", 1600x900, 3 */
rb_process_memory process;
if (rb_process_get_memory(&process)) { /* process.resident_bytes */ }
```
```sh
./build/debug/bin/reborn-cmd 7777 stats memory.stats renderer.info
```

## Sandbox
L turns the overlay on and off (off at start), over whatever hall the gallery shows
([sandbox.md](sandbox.md)): the frame-time graph (bottom left) and, above it, the stats panel.
Left: fps and steps per second, frame / work / update / render times and the input's age
(average, 1% for frames, maximum), the GPU and its type, present mode and vsync, swapchain size and images, validation
errors (red from the first) and warnings. Right: memory used and peak per tag, the two arenas with
their committed pages (`comm`), the process's resident memory and its peak.

## Decisions
- The engine measures and publishes, the sandbox draws; an engine overlay later (ADR 0025, A3).
- One-second window: average, 99th percentile from a histogram, maximum; work, update, render
  (B4).
- One `rb_renderer_info` struct (C1); commands for agents (D); process memory from the OS, GPU
  memory later (M2); every build (E).
- The input's age at hand-over, not an estimate to the screen (ADR 0037, C2).

## Future work
- GPU memory: our device allocations and the heap budget (`VK_EXT_memory_budget`).
- GPU time with timestamp queries; timed scopes per subsystem (the profiler).
- An overlay any game can turn on, on the debug UI.

## History
| Version | Date | Change |
|---|---|---|
| v0.2.0 | 2026-11-27 | First version: frame statistics, renderer info, process memory, commands, the sandbox's stats panel |
| v0.3.0 | 2026-11-29 | The sandbox's overlay over the gallery, L on and off; the threads in a hall of their own (ADR 0034) |
| v0.3.0 | 2026-12-06 | Vsync switched while running, to measure without the refresh's pace; `renderer.info` names it `on` or `off` (ADR 0039) |
| v0.3.0 | 2026-12-06 | The input's age, average and maximum, in the statistics, `stats` and the overlay (ADR 0037) |
| v0.4.0 | 2026-12-16 | `rb_renderer_info` names the backend (ADR 0065) |
