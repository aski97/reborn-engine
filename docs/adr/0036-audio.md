# 0036 — Audio

- **Status:** Proposed
- **Date:** 2026-11-29

## Context
Orbit's sounds need audio output, and the engine has none. A sound card's converter (the DAC)
reads samples at a fixed rate, 48 000 frames a second for us (a frame is one sample per channel),
and never waits. Nobody can hand it one sample every 21 µs, so the OS gives it a buffer that a
program refills in blocks, typically every 10 ms (480 frames, 3 840 bytes in stereo `float`).
When a block is late the buffer runs dry (an *underrun*) and the listener hears a click. A late
video frame repeats the previous picture, a late audio block is a hole. A large buffer survives
longer stalls but delays every sound: whatever is already queued plays first.

ADR 0033 gave us named threads, atomics and logging from other threads for this reason: the game
loop waits for vsync, rebuilds swapchains and reads files, so it cannot refill a 10 ms buffer on
time. Each OS has its own audio API, and machines without any device exist (the build container,
CI runners). The work comes in steps: the device first (this group), then the mixer, WAV files,
the game's sounds and a capture command, each adding its group here. A system audio library on
Linux needs approval, as X11 did (ADR 0006).

## Options
**A. Windows API**
1. WASAPI, shared mode, event-driven — the native low-level API since Vista: every other API
   (DirectSound, waveOut, XAudio2) runs on top of it. The thread waits on an event the device
   signals every period, then fills the free part of the buffer. COM, usable from C through
   `lpVtbl`. `AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM` lets Windows convert our format to the device's.
   Only system DLLs (`ole32`).
2. XAudio2 — a game library with voices, a mixer and resampling built in; less to write and less
   to learn. Its callbacks run on its own thread, which may not log (ADR 0033). C++-oriented.
3. waveOut — simple; 50–100 ms of latency, through a compatibility layer.

**B. Linux API**
1. PulseAudio's simple API (`libpulse-simple.so.0`) — six functions, a blocking write. PulseAudio
   and PipeWire (`pipewire-pulse`) servers both speak it, which covers today's desktops and WSLg.
   No device list, no change notifications (the asynchronous API has them, at much more code).
2. ALSA (`libasound.so.2`) — the layer under the servers, closest to the hardware. `"default"`
   reaches the servers through a plugin that WSLg does not configure.
3. PipeWire (`libpipewire-0.3`) — the newest; absent where PulseAudio runs, a heavy API.

**C. How the engine reaches the Linux library**
1. Linked (`-lpulse-simple`) — no code; without the library the executable does not start.
2. Opened at run time (`rb_platform_library_open`, as Vulkan: ADR 0013, B2), headers from
   `libpulse-dev` — a missing library is a logged error and a silent game.

**D. Sample format inside the engine**
1. 32-bit `float`, stereo, 48 kHz — most devices' own mix format. Sums cannot overflow, a volume
   is a multiplication, the clamp comes once at the end. The OS converts to the device.
2. 16-bit integers — half the memory, the common WAV format; sums overflow without a wider
   accumulator.

**E. Latency**
1. About 30 ms of buffer, refilled in 10 ms periods, underruns counted and logged.
2. About 100 ms — survives longer stalls; the delay is heard.

**F. No device**
1. A null backend: a thread that takes blocks at the device's pace and drops them. The engine's
   side runs as with a device, so state and (later) captures work in CI.
2. No audio at all: playing does nothing.

**G. A device lost while playing** (headphones unplugged, the server restarted)
1. Switch to the null backend, logged: silence until the game restarts.
2. Switch to the null backend and try the real ones again every 2 seconds.

**H. How a backend is chosen and swapped** (F and G swap them while the game runs)
1. At compile time, one per OS (as the platform layer, ADR 0006) — a swap to the null backend
   becomes `if`s scattered through the code.
2. A table of functions per backend, all compiled in, tried in order (Windows: WASAPI; Linux:
   PulseAudio; then the null one) — a new backend is a file and a line in the list; the rest of
   the engine never knows which one runs.
3. Dynamic plugins, one DLL or shared object per backend, loaded by name — backends shipped
   without rebuilding the engine; a stable binary interface, versions and more files to ship.
   Something for mods or third parties; it can be built on H2 later, a plugin handing over the
   same table.

## Decision
**A1, B1 (approved), C2, D1, E1, F1, G2, H2.**
- **API (`reborn/audio.h`):** the app starts audio from `rb_app_config.audio` (fields default to
  zero: `backend` NULL tries the platform's backends in order, then the null one, `"null"` forces
  silence; `latency_ms` 0 is 30, 10..500 allowed) and stops it after the game's shutdown; games
  reach it with `rb_app_audio`. `rb_audio_get_stats` says which backend and device play, the
  buffer the device granted, frames and writes so far, underruns, the longest gap between two
  writes, devices lost, and the last block's peak. Until the mixer exists, a test tone
  (`rb_audio_set_test_tone`, a sine at a given frequency, faded in and out over 5 ms so it does
  not click) is what plays. `rb_audio_stall` makes the audio thread sleep once, to hear an
  underrun and see it counted.
- **Thread:** one engine thread, `"audio"`, owns the device: it opens it, waits for room, has the
  block computed, writes it, and closes it at shutdown. Every backend call happens there, so
  WASAPI's COM is initialized on that thread only. Main thread to audio thread: atomics for now
  (the tone, a stall), the SPSC ring with the mixer's commands. Audio thread to main thread:
  atomic counters, and a ring of events (a device opened, a device lost) drained once a frame
  by the app, which is where the device's name crosses threads.
- **Backends (`audio/audio_backend.h`):** a table of a name, the size of its state, and four
  functions: `open` (the format, the latency; reports the buffer granted and the device's name;
  quiet on retries), `wait` (blocks until frames can be written, at most about a period, and
  says how many), `write`, `close`. `wait` and `write` return false when the device is lost.
  The state's memory comes from the main thread at startup, as large as the largest backend's
  (allocators belong to the main thread, ADR 0033). WASAPI lives in
  `platform/win32/wasapi_audio.c`, PulseAudio in `platform/linux/pulse_audio.c`, the null
  backend in `audio/audio_null.c` (clock and sleep only: the same on both platforms).
  - **WASAPI:** the default render endpoint, shared mode, the event-driven flag plus
    `AUTOCONVERTPCM` and `SRC_DEFAULT_QUALITY`, a buffer of `latency_ms`, primed with silence
    before it starts. `wait` waits on the event (100 ms at most), then the free frames are the
    buffer's size minus its padding. GUIDs are defined in the file, not taken from `uuid.lib`.
  - **PulseAudio:** `pa_simple_new` with `FLOAT32LE`, 48 kHz, stereo, a target length of
    `latency_ms` and requests of 10 ms. `pa_simple_write` blocks while the server's buffer is
    full, so `wait` always offers a period. The server converts to the sink.
  - **Null:** a device simulated on the clock: it plays 48 000 frames a second from a buffer of
    `latency_ms`; after a stall it skips what it missed, as a real device does.
- **Underruns, measured the same way on every backend:** each write fills the device's buffer
  (WASAPI writes every free frame, PulseAudio's write returns once the server's buffer is full),
  so a write that starts more than the buffer's length after the previous one ended found it
  empty. The engine counts those and keeps the longest gap. With PulseAudio the length is the one
  asked for, and a server that grants more can make a long stall look like an underrun that was
  not one.
- **Lost devices:** a failed `wait` or `write` closes the device and logs it, the null backend takes
  over at once, and every 2 seconds the backends before it are opened again, quietly; the first
  that opens takes over. A game started without any device stays on the null backend with no
  retries (the build container would retry forever). A new default device that does not
  invalidate the old one (headphones plugged in) is not followed: that needs WASAPI's device
  notifications, in the backlog.
- **Commands:** `audio.state` (the statistics), `audio.tone <hz|off>`, `audio.stall <ms>`.
- **Approval:** `libpulse-simple` (and the `libpulse` it loads) as a Linux system library,
  opened at run time; `libpulse-dev` in the build container for its headers.

## Consequences
- Every game opens the audio device at startup and keeps it fed with silence until it plays
  something; a game without sound can choose `"null"`.
- Sound reaches the listener about 30 ms after the block is computed, plus what the OS mixer adds.
- Tests choose the null backend: the same results with or without a device.
- The audio thread runs at normal priority. A higher one (MMCSS on Windows) waits until
  measured underruns call for it, with the priority field of `rb_thread_desc` in the backlog.
- Not yet: the mixer and its commands over the SPSC ring, WAV decoding, sounds, `audio.capture`;
  device lists and choosing a device; ALSA or PipeWire backends; recording.
