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

### The mixer
The device plays one stream, a game several sounds at once (a bounce over the music, a miss half a
second later). Sound waves add up in the air, and samples do the same: mixing is a sum, sample by
sample, each sound times its volume, the sum times a master volume. A *sound* is samples in
memory; a *voice* is a sound playing, with its own position and volume: one sound can have several
voices. The game asks on the main thread, the voices live on the audio thread, which must never
wait for it (the main thread may sit 16 ms in vsync): requests cross on the SPSC ring.

**I. What a sound is, and who holds its samples**
1. Samples in the engine's format (`float`, 48 kHz, mono or stereo), copied by the engine when
   the sound is created and reached through a handle (ADR 0007); WAV files will become these. The
   game may free its buffer at once.
2. The game keeps the samples and passes a pointer — no copy; a buffer freed while it plays is read
   by the audio thread after the free.

**J. Destroying a sound that plays**
1. Destroy sends a command: the audio thread fades out the voices that play it and answers; the
   memory is freed when the answer arrives, a frame or two later.
2. Sounds live until shutdown, no destroy — simplest, enough for Orbit; a game that changes levels
   piles them up.
3. A reference count, atomic, shared by both threads — more fragile.

**K. Voices: how many, and when they run out**
1. A fixed table of 32. Full: the new voice takes the place of one that is fading out, else of
   the oldest that does not loop (old voices are mostly over, music is left alone); every voice
   looping: the new one is dropped. Both counted.
2. Full: the new voice is always dropped, counted — a bounce may go unheard right when it matters.
3. A table that grows — allocations on the audio thread.

**L. How a sound is played**
`rb_audio_play_sound(audio, sound, desc)` returns a voice handle the game may keep (to stop it) or
ignore; `desc` may be NULL and its fields default to zero (`volume_db`, `loop`; pan and pitch wait
for a game that asks). The volume:
1. In decibels: 0 is the sound as recorded, -6 about half the amplitude. The zero default works,
   and the scale follows the ear, which hears ratios, not differences.
2. Linear 0..1, 0 meaning 1 — a voice cannot start silent to be raised later.
3. Explicit arguments, no desc — every new field (pan, pitch) changes every call.

**M. A sum beyond 1.0** (two sounds at 0.5 and 0.7)
1. Clamped to [-1, 1] at the end, the samples clamped counted — loud sums distort, and an agent
   sees it without hearing.
2. A limiter that lowers the gain smoothly before the clamp — better sound, a concept more.

**N. The test tone**
1. Kept, a diagnostic source summed with the voices under the master: `audio.tone` checks that
   sound comes out in any game, without assets.
2. Removed: the sandbox's generated sounds replace it, `audio.tone` goes.

## Decision
**A1, B1 (approved), C2, D1, E1, F1, G2, H2; the mixer I1, J1, K1, L1, M1, N1.**
- **API (`reborn/audio.h`):** the app starts audio from `rb_app_config.audio` (fields default to
  zero: `backend` NULL tries the platform's backends in order, then the null one, `"null"` forces
  silence; `latency_ms` 0 is 30, 10..500 allowed) and stops it after the game's shutdown; games
  reach it with `rb_app_audio`. `rb_audio_get_stats` says which backend and device play, the
  buffer the device granted, frames and writes so far, underruns, the longest gap between two
  writes, devices lost, and the last block's peak. A test tone (`rb_audio_set_test_tone`, a
  sine at a given frequency, faded in and out over 5 ms so it does not click) was what played
  before the mixer, and stays beside it (N1). `rb_audio_stall` makes the audio thread sleep once, to hear an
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
- **Mixer API (`reborn/audio.h`):** `rb_audio_create_sound` (an `rb_sound_desc`: samples, frames,
  channels 1 or 2, a name for logs and agents) copies the samples and returns an `rb_sound`;
  non-finite samples refuse the sound, logged. `rb_audio_destroy_sound`, `rb_audio_sound_is_valid`.
  `rb_audio_play_sound` (an `rb_sound_play_desc`: `volume_db`, `loop`) returns an `rb_voice`;
  `rb_audio_stop_voice` fades a voice out, ended and stale voices ignored. `rb_audio_set_volume`
  sets the master. Volumes are in dB from `RB_AUDIO_VOLUME_DB_MIN` (-80: silence) to
  `RB_AUDIO_VOLUME_DB_MAX` (+12), clamped, NaN silent; `rb_audio_db_to_gain` and
  `rb_audio_gain_to_db` convert. Names follow the renderer's textures
  (`rb_renderer_create_texture`). At most 256 sounds alive, as many textures.
- **Files, by thread:** `audio/audio.c` is the audio thread (the device loop, taking requests,
  answering releases); `audio/audio_sounds.c` is the main thread's side (sounds, voice numbers,
  the master); `audio/audio_state.h` holds the state both share, each field marked with the
  thread that writes it.
- **Sounds (main thread):** a handle pool and a table of samples, frames and channels; the samples
  come from the heap (sounds come and go, the app's persistent arena does not free), under
  `RB_MEMORY_TAG_AUDIO`. A destroyed sound is invalid at once, its slot and samples freed when the
  audio thread answers (J1); sounds still alive at shutdown are freed by it, after the thread
  stopped.
- **Voices (audio thread):** 32 (K1), each a pointer to the samples, its frames and channels, its
  position, its gain, a fade and its age. Mono plays the same on both channels. A voice starts at
  full volume (a fade-in would blunt the attack the sound was recorded with); a stop fades it out
  over 5 ms (240 frames), as the tone does; a loop starts over at its first frame; a voice whose
  sound ends is free. Taking the place of a voice cuts it: it is fading or the oldest.
- **Voice handles:** the main thread numbers voices from a counter (never 0) and returns the
  number at once; the audio thread finds it among its 32 when a stop arrives, and a number it
  does not find has ended. No answer is needed, so `rb_audio_play_sound` never waits.
- **Between threads:** commands (play, stop, release a sound) on an SPSC ring of 256: a full ring
  drops play and stop, logged and counted, and keeps a release for the next frame (it must
  arrive, or the memory stays). Answers to releases on a second ring, as large as the sounds
  alive can be, so it is never full. The master volume and the tone are atomics, as before. The
  audio thread reports in atomics: voices playing, taken, dropped, samples clamped, and each
  voice's sound and position for `rb_audio_get_voices` (a snapshot: a value may be a block older
  than another).
- **The block:** the tone writes the chunk (or silence), the voices are added to it, then the
  master, moved toward the asked volume by at most 1/240 a frame (no click on a change), then the
  clamp (M1), counted. The mixer (`audio/audio_mixer.c`) is pure, frames in and frames out, and
  tested without a thread.
- **Commands:** `audio.state` gains sounds, voices, voices taken and dropped, commands dropped,
  samples clamped and the master volume; `audio.volume <db>` sets it.
- **Approval:** `libpulse-simple` (and the `libpulse` it loads) as a Linux system library,
  opened at run time; `libpulse-dev` in the build container for its headers.

## Consequences
- Every game opens the audio device at startup and keeps it fed with silence until it plays
  something; a game without sound can choose `"null"`.
- Sound reaches the listener about 30 ms after the block is computed, plus what the OS mixer adds.
- Tests choose the null backend: the same results with or without a device.
- The audio thread runs at normal priority. A higher one (MMCSS on Windows) waits until
  measured underruns call for it, with the priority field of `rb_thread_desc` in the backlog.
- A sound is in memory whole: fine for effects, too large for music (3 minutes of stereo are 69 MB),
  which will be streamed.
- Loud sums distort instead of being limited; a voice taken by a new one stops with a click.
- Not yet: WAV decoding, the game's sounds, `audio.capture`; pan, pitch and resampling; changing
  a voice's volume while it plays; device lists and choosing a device; ALSA or PipeWire backends;
  recording.
