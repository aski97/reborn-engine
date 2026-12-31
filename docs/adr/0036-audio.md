# 0036 — Audio

- **Status:** Accepted
- **Changed by:** [0067](0067-pulseaudio-without-blocking.md) (B1: PulseAudio through its
  asynchronous API, which tells the buffer granted),
  [0099](0099-groups-of-voices-and-fades.md) (K1: of the voices fading out, the one nearest to its
  end gives its place; a stop takes the time asked), [0100](0100-music-in-qoa.md) (I1: a sound
  loaded from a QOA file stays compressed, and its voices decode it)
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

### WAV files
A game's sounds come from files. WAV (RIFF, 1991) holds the mixer's own kind of data: samples,
uncompressed, after chunks that say how to read them (`fmt `: format, channels, rate, bits) and
others to skip (`LIST` metadata, `fact`, `cue `). The samples may be 8-bit unsigned (128 is
silence), 16, 24 or 32-bit signed, or 32-bit `float`, at any rate: 44 100 Hz (the CD's) more often
than ours. Played as they are at 48 kHz, 44.1 kHz samples would run 8.8% fast, a semitone and a
half high: the values between the file's samples must be computed (*resampling*). Straight lines
between them add frequencies that were not there (*imaging*); going down in rate, frequencies
above the new Nyquist limit (half the rate) fold back into the audible range (*aliasing*).

**O. Which WAV files are read**
1. PCM at 8, 16, 24 and 32 bits and `float` at 32, mono or stereo, in the classic header and in
   `WAVE_FORMAT_EXTENSIBLE` (which tools write for 24 bits); compressed formats (ADPCM, µ-law),
   64-bit `float` and more than 2 channels refused, logged — what editors and sound packs write.
2. 16-bit PCM only — a fifth of the code; 24-bit files and Audacity's `float` export refused.

**P. Rates other than 48 kHz**
1. Refused: assets prepared beforehand — no code; the most common rate refused.
2. Linear interpolation — ten lines; imaging and, going down, aliasing.
3. Windowed sinc (Shannon's interpolation, truncated by a window), with the cutoff lowered to the
   new Nyquist limit going down — the standard of quality; more code and a concept (filters).
   Done once at load, its cost does not matter.
4. The sound kept at its rate, the voice stepping by fractions — that is pitch (backlog), and the
   cost moves to the audio thread, every block.

**Q. The API**
1. The decoder and the resampler internal and pure (bytes in, samples out), tested without a
   thread or a file; games call one function, `rb_audio_load_sound(audio, path, desc)`.
2. A public decoder too (`rb_wav_decode`), for sounds from memory — no user yet.

**R. Where the sandbox's (and later the games') WAV files come from**
1. Made by us with a free program (jsfxr, Audacity).
2. Generated by a script of ours — reproducible, but not files from real tools.
3. Downloaded, under a license that lets a public repository redistribute them: CC0 (public
   domain) — Freesound and OpenGameArt filtered by license, Kenney's packs. External content:
   needs approval. Royalty-free bundles that forbid redistributing the files (Sonniss), Pixabay's
   license and non-commercial ones (BBC) do not fit.

### Capture
An agent cannot hear. `screen.capture` gives it the image; for sound it has `audio.state`'s peak
and counts, which say that something plays, not what. `audio.capture` saves what the mixer gave
the device as a WAV file, to read, measure or listen to. Unlike a frame, sound is a span of time
that the audio thread hands to the device and forgets: it can only be kept while it passes. And
`step N` runs N steps at once while sound plays in real time, so the sounds of those steps start
in the same block: checking sound means letting the game run.

**S. Which span is saved**
1. The last seconds: the audio thread copies every block into a ring of 10 s (3.8 MB), and
   `audio.capture` saves the past, replying at once like `screen.capture` — the agent acts, then
   asks what was heard. Memory and a 7.5 KB copy every 10 ms, always.
2. The next seconds: the command starts a recording and the file is ready later — no fixed
   memory, but the agent must foresee, and poll for the file; no command works so today.
3. Start and stop commands — flexible, the same foresight, and a memory limit anyway.

**T. How the samples reach the main thread** (with S1)
1. A request on the command ring: the audio thread copies the last seconds into a buffer at its
   next block and answers; the main thread waits (a block or two) — the protocol releases already
   use, and the main thread waits, never the audio thread. The copy (1.9 MB for 5 s) takes the
   audio thread under a millisecond.
2. The main thread reads the ring itself, checking a counter before and after to detect an
   overwrite — nothing for the audio thread to do, but reading memory another thread writes is
   undefined behavior even when detected.

**U. The file's format**
1. 32-bit `float`, 48 kHz, stereo: the mixer's numbers exactly, read back unchanged by our
   decoder, opened by Audacity, VLC and browsers. 1.9 MB for 5 s.
2. 16-bit PCM: half the size, read everywhere, but rounded: no exact comparison.

**V. The API**
1. A public function (`rb_audio_save_capture`), which the command calls, for the sandbox and one
   day a game.
2. The command only, the rest internal — capture is for agents.

### The game's sounds
Orbit's rules already say what happened in a step, as events (ADR orbit-0001): the view answers them
with effects and log lines. A sound is one more answer to the same events. Every layer of a game
but the glue is tested without a window (ADR 0014); playing needs the engine's audio, which a
game's tests do not have.

**W. Who starts a game's sounds**
1. The view chooses them into a list, as it starts effects, and the glue plays the list — no new
   file; the view, a drawing layer, grows a second job.
2. The view plays them itself, given `rb_audio` — the least code; the view's tests need audio.
3. A layer of its own, `<game>_sound`, after the view: the events choose the sounds (pure,
   tested), and the same file loads and plays them through the engine; the glue calls it once a
   step — sound apart from drawing, a file more per game.

**X. Which events sound**
1. A bounce, a miss, the game over — what the player must hear.
2. Also the launch, a new game, pause and resume — every change of phase answered.

## Decision
**A1, B1 (approved), C2, D1, E1, F1, G2, H2; the mixer I1, J1, K1, L1, M1, N1; WAV files O1, P3,
Q1, R3 (approved); capture S1, T1, U1, V2 (approved); the game's sounds W3, X2 (approved).**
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
- **Loading (`reborn/audio.h`):** `rb_audio_load_sound(audio, path, desc)` reads the whole file
  (`rb_file_read`, the root from an `rb_sound_load_desc` whose fields default to zero, as
  `rb_file_read_desc`'s), decodes it, converts it to 48 kHz and creates the sound, named after the
  path unless the desc names it. The samples land in the sound's own block: no copy is made after
  the conversion. `rb_audio_get_sound_info` tells a sound's name, frames, channels and the format
  it was loaded from (rate, bits, `float`; zero for a sound made from samples), for the sandbox and
  `audio.sounds`, a new command listing the sounds alive.
- **WAV (`audio/wav.c`):** the chunks are walked one by one, whatever their order, a padding byte
  after an odd size, unknown ones skipped; the RIFF size is not trusted (streaming writers leave
  it wrong). `fmt ` must say PCM (1), `float` (3) or extensible (`0xFFFE`, its sub-format GUID
  checked); the block size must be channels times bytes per sample; rates from 8 000 to
  384 000 Hz. A `data` chunk longer than the file is cut to whole frames, with a warning.
  Samples are scaled by their container's full scale (`s / 32768` for 16 bits, `(b - 128) / 128`
  for 8), 24 bits sign-extended without shifting a negative value (undefined in C); `float`
  samples are kept beyond ±1 (the mixer clamps the sum) and refused if NaN or infinite. Bytes are
  read as little-endian whatever the host.
- **Resampling (`audio/resample.c`):** each output frame `n` sits at input position
  `n × in_rate / out_rate`, computed in integers (no drift over long sounds). Its value is the
  sum of the input samples within 32 zero crossings on each side, each times a windowed sinc:
  `sinc(c·x) × blackman(c·x / 32)`, `x` the distance in input samples, `c` the cutoff, 0.95 of the
  lower of the two Nyquist limits (the 5% leaves room for the filter's slope). The weights are
  divided by their sum, so a constant stays exactly constant; samples before the start and after
  the end are silence. *Polyphase:* the weights depend only on where the output frame falls
  between two input frames, its phase, and with whole rates there are `out_rate / gcd(in_rate,
  out_rate)` phases (160 from 44.1 kHz, 320 from 22.05, one from 96): each phase's weights are
  computed once, then the loop is products and sums, about 70 a frame going up from 44.1 kHz, 137
  going down from 96. A rate with more than 4 096 phases (47 999 Hz) computes them frame by frame,
  a hundred times slower. A sound already at 48 kHz is not touched.
- **Content:** downloaded sounds are CC0 only, each listed in its assets folder's `CREDITS.md`
  (file, source, author, license) even though CC0 asks for nothing: where a file came from stays
  known.
- **Capture:** after each successful write the audio thread copies the block into a ring of the
  last 10 s (`AUDIO_CAPTURE_SECONDS`), allocated at startup. `audio.capture [path] [seconds]`
  (default `capture-<frame>.wav`, 5 s, at most 10) queues a request with a buffer `rb_audio` owns
  (allocated at the first capture, the ring's size); the audio thread copies the last frames into
  it before its next block and publishes the request's number (release). The main thread waits
  for that number, at most 2 s (beyond the longest stall); a request it gave up on is still
  answered later, in order, into the same buffer, so the buffer is never freed under the audio
  thread. Fewer frames come back when audio has not run that long. The file is a WAV of 32-bit
  `float` (format 3: `fmt ` of 18 bytes, a `fact` chunk with the frames), written whole with
  `rb_file_write`. The reply names the path, frames, seconds, the peak and the bytes, with the
  frame and step. Capture is internal (`audio_internal.h`), for the command; it has no sandbox
  hall: it is for agents.
- **Orbit's sounds (`games/orbit/src/orbit_sound.c`):** the layers become rules, input, view,
  sound, glue (ADR 0014's, plus the sound layer for a game that has sounds). `orbit_sound_cues`
  turns a step's events into cues (a sound and its volume in dB), pure and tested; READY makes no
  sound (STARTED comes in the same step), pause and resume share a click. A step asks for each
  sound once at most: voices started in one step start in the same block, so two of one sound
  would play as one, louder (P pressed four times between two steps). `orbit_sounds_load`
  loads the six WAV files from `assets/sounds/` at init, `orbit_sounds_play` plays a step's cues
  after the view's update, `orbit_sounds_destroy` frees them at shutdown. A file that fails to
  load is logged and stays silent (its handle is zero, which the engine ignores): the game plays
  without it. A volume per sound in one table evens out files recorded at different levels.
  The files are CC0 from Freesound, chosen by listening, in the game's `assets/CREDITS.md`.
- **Blink's sounds (`games/blink/src/blink_sound.c`):** the same shape, five sounds (a new game, a
  hit, a click beside the square, a lost square, the game over). The last square lost and the
  game over come in the same step: the game over plays alone. Loading a list of files stays in
  each game: the asset manager (backlog) will load, share and free assets for every game, and a
  helper that loads a list would be replaced by it.
- **Approval:** `libpulse-simple` (and the `libpulse` it loads) as a Linux system library,
  opened at run time; `libpulse-dev` in the build container for its headers. CC0 sounds from
  Freesound, OpenGameArt and Kenney.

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
- A file's rate is converted once, at load, at a quality the ear cannot tell from the original
  (a converted sine is off by less than 10⁻⁴). Loading costs about 10 ms a second of sound from
  44.1 kHz in a release build, 30 ms from 96 kHz stereo, three to four times more in debug: games
  load at startup, not during a step.
- Every game keeps the last 10 s of its sound in memory (3.8 MB) and copies each block once more;
  the first capture adds a buffer as large.
- Not yet: compressed formats; pan and pitch; changing
  a voice's volume while it plays; device lists and choosing a device; ALSA or PipeWire backends;
  recording.
