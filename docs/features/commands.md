# Commands

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-24) |
| **Updated** | v0.4.0 (2026-12-19) |
| **Code** | `engine/include/reborn/command/command.h`, `engine/src/command/`, `engine/src/app/app_commands.c`, `engine/src/app/app_input.c`, `engine/src/app/app_screen.c`, `engine/src/app/app_stats.c`, `engine/src/core/os/*/…_socket.c`, `tools/reborn-cmd/` |
| **ADRs** | [0022](../adr/0022-command-system.md), [0023](../adr/0023-input-injection.md), [0024](../adr/0024-screen-capture-and-png.md), [0025](../adr/0025-frame-statistics.md), [0038](../adr/0038-hash-map-and-name-hashes.md), [0064](../adr/0064-replies-written-in-json.md) |

## Summary
Named actions with arguments (`step 10`, `blink.state`), each answering with one JSON line. They
reach a running game from a script given at startup or from a local connection, so an agent or a
script can pause a game, advance it step by step and read its state, on Windows and Linux alike.

## Spec
- **Sources:** `--script <file>` runs the file's lines, replies on stdout (the log is on stderr);
  `--listen <port>` accepts lines on `127.0.0.1:<port>`, one client at a time, replies on the
  connection. `--listen 0` takes any free port (logged). Both can be given together. A script or
  an agent that plays also passes `--save-dir <folder>`: the game's saves and log go there, and the
  player's stay untouched ([files.md](files.md)).
- **When:** once per frame, before its steps, on the main thread. A script runs its lines until a
  `wait`, its end or a quit; the server runs every complete line received. At the script's end the
  game keeps running.
- **Line:** words split by spaces and tabs, `"..."` groups words (`\"` and `\\` inside), a word
  starting with `#` starts a comment. Empty lines and comments get no reply. At most 1023 bytes,
  its ending not counted, and 16 words; a line ends at `\n` (a `\r` before it is dropped).
- **Reply:** `{"id":N,"ok":true,"from":"socket","line":"...","result":{...}}` or `"ok":false` with
  `"error":"..."` (at most 511 bytes: a longer one ends with `...`). `id` and `ok` always come
  first. `from` is `socket` or `script:<line>`. At most 16 KiB. Floats in the fewest digits that
  read back the same, whole ones below 2^53 without an exponent (`160`); NaN and infinities as
  `null`. In `result`, an array for what is told by its place or its number (`targets`, each with
  its `id`), its order kept; an object for what is looked up by a name (`widgets`), whose order is
  not promised.
- **Pause:** owned by the engine. Paused, each frame pumps the window and delivers events to
  `on_event`, runs no `update`, and still renders. The step clock drops the paused time.
- **Engine commands:** [below](#engine-commands), in every game.
- **Names:** the commands that drive the run, and `stats`, which reports on it, have none
  (`help`, `step`...); every other engine command lives in its subsystem's group (`input.*`,
  `screen.*`, `memory.*`, `renderer.*`); game commands carry the game's prefix.
- **Game commands:** registered in `init`, a table at once with `rb_app_register_commands` (all
  or none) or one with `rb_app_register_command`; names lowercase with
  the game's prefix (`blink.state`). At most 64 commands in all. Each game's README lists its
  own. The sandbox has `sandbox.clear [<r> <g> <b>]`,
  `sandbox.seed <n>`, `sandbox.goto <hall|area|all>` and `sandbox.state`
  ([sandbox.md](sandbox.md)).
- **Client:** `reborn-cmd <port> <line>...` prints each reply; exit code 0 all succeeded, 1 one
  failed, 2 no game or no reply within 60 s.
- **Not yet:** the in-game console, console variables, several clients at once.

## Engine commands

| Command | What it does | Result |
|---|---|---|
| `help [name]` | every command, or one | `commands`: name → `usage`, `summary` |
| `status` | the state of the run | `frame`, `step`, `paused`, `game_time`, `step_seconds`, `window` (`width`, `height`, `minimized`) |
| `pause` | stops the updates; events and rendering go on | `step` |
| `resume` | starts the updates again | `step` |
| `step [count]` | pauses, then runs `count` steps (1 by default, at most 100000) at once | `ran`, `step` |
| `quit` | ends the run | — |
| `wait <steps>` | scripts only: runs the next line after this many steps; refused while paused | `until_step` |
| `input.key <key> <down\|up>` | presses or releases a key in the next step | `step` |
| `input.tap <key>` | presses a key in the next step, releases it in the one after | `step`, `release_step` |
| `input.button <button> <down\|up> [<x> <y>]` | presses or releases a mouse button in the next step, at a point if given | `step` |
| `input.click <x> <y> [button]` | moves there and presses (left) in the next step, releases in the one after | `step`, `release_step` |
| `input.mouse <x> <y>` | moves the mouse in the next step | `step` |
| `input.wheel <dy> [dx]` | turns the wheel in the next step (notches, positive up and right) | `step` |
| `input.real [on\|off]` | turns keyboard and mouse on or off at once; no argument: as now | `real` |
| `input.sampling [late\|early]` | reads the input after the frame's waits (late, the default) or before them, to compare; no argument: as now | `sampling` |
| `input.state` | what the engine sees | `keys` and `buttons` down (`real` or `injected`), `mouse` (`x`, `y`, `in_window`), `real`, `waiting`, `next_step` |
| `screen.capture [path]` | renders a frame now and saves it as PNG (`screenshot-<frame>.png` by default) | `path`, `width`, `height`, `bytes`, `frame`, `step` |
| `stats` | frame statistics of the last second | `seconds`, `frames`, `steps`, `fps`, `steps_per_second`, `frame_ms` (`avg`, `p99`, `max`), `work_ms`, `update_ms`, `render_ms`, `input_age_ms` (`avg`, `max`) |
| `memory.stats` | memory by tag, the arenas, the process | `tags` (name → `live`, `peak`, `blocks`), `arenas` (`persistent`, `frame` → `used`, `peak`, `committed`, `reserved`), `process` (`resident`, `peak_resident`) |
| `thread.stats` | the threads alive (not the main thread) | `count`, `threads` (each: `id`, `name`, `running`, `log` (`queued`, `capacity`, `dropped`), `log_call_us` (`calls`, `last`, `avg`, `max`)) |
| `audio.state` | what plays and how well | `backend`, `device`, `sample_rate`, `channels`, `buffer_frames`, `buffer_ms`, `frames`, `writes`, `underruns`, `longest_gap_ms`, `devices_lost`, `retrying`, `peak`, `tone_hz`, `sounds`, `voices`, `voices_taken`, `voices_dropped`, `commands_dropped`, `clipped`, `volume_db` |
| `audio.sounds` | the sounds alive | `count`, `sounds` (each: `id`, `name`, `frames`, `seconds`, `channels`; loaded from a file: `source_rate`, `source_bits`, `source_float`) |
| `audio.capture [path] [seconds]` | saves the last seconds played (5, at most 10) as a 32-bit float WAV, by default `capture-<frame>.wav` | `path`, `frames`, `seconds`, `peak`, `bytes`, `frame`, `step` |
| `audio.volume <db>` | sets the master volume: 0 as recorded, -80 silent, at most +12 | `volume_db` |
| `audio.tone <hz\|off>` | plays the test tone, a sine (20..20000 Hz), or stops it | `tone_hz` |
| `audio.stall <ms>` | the audio thread sleeps once (at most 1000 ms): an underrun when longer than the buffer | `stall_ms` |
| `renderer.info` | what the renderer runs on | `backend` (`vulkan`, `null`), `gpu` (`name`, `type`), `present_mode`, `vsync` (`on`, `off`), `swapchain` (`width`, `height`, `images`), `validation` (`enabled`, `errors`, `warnings`) |
| `renderer.vsync [on\|off]` | asks for vsync on or off; the swapchain follows at the next frame; no argument: as now | `vsync`, `present_mode` (still the old one right after a change) |

- **Keys** are named as `rb_key_name` spells them, any case, `_` for a space (`space`, `a`, `f1`,
  `left_ctrl`, `keypad_1`); **buttons** `left`, `right`, `middle`, `x1`, `x2`; **positions** in
  window pixels.
- **Injected input** waits for the next step, at most 64 at once: a paused game sees it at the next
  `step`.
- **`screen.capture`** shows the game as the player sees it, rendered at the moment of the command:
  the same steps give the same image. Relative paths start at the working directory. It fails while
  the window is minimized.

More on each group: [input](input.md), [screen](screen-capture.md), [stats and memory](statistics.md),
[threads](threads.md), [audio](audio.md), [renderer](renderer.md).

## Design
```mermaid
flowchart LR
    S["--script file"] --> R[app_commands.c<br/>once per frame]
    N["reborn-cmd"] -- "TCP 127.0.0.1" --> SV[command_server.c] --> R
    R --> RUN["command.c<br/>split, find, check, call, reply"]
    RUN --> E["engine commands<br/>pause, step, input.*, screen.*..."]
    RUN --> G["game commands<br/>blink.state..."]
    RUN -- "JSON line" --> OUT["stdout / connection"]
```
- `command.c`: splitting, the registry, the reply around an embedded JSON writer that the handlers
  write to (ADR 0047, 0064). A handler that leaves a list open, or breaks another of the writer's
  rules, is asserted; in release its reply is an error. The registry is a fixed table in
  registration order (what `help` lists) and a hash map from the name's hash to its index
  (ADR 0038), sized for the whole table once; a name whose hash another name already has is refused.
  No app, file or socket: tests feed it strings.
- `command_script.c`: the file read whole with `rb_file_read` (ADR 0032; any UTF-8 path, pipes
  too), freed when the commands stop, then line by line.
- `command_server.c`: non-blocking listener and client, a line buffer; never blocks the loop.
- `core/os/os_socket.h`: Winsock / POSIX sockets behind one interface, shared with `reborn-cmd`.

## API
```c
static void cmd_score(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    my_game *game = state;
    rb_json_writer *json = rb_command_reply_get_json(reply);   /* inside "result" */
    rb_json_write_u64(json, "score", game->score);
    rb_json_write_array_begin(json, "balls");                  /* a list: no key per item */
    for (u32 i = 0; i < game->ball_count; ++i) {
        rb_json_write_object_begin(json, NULL);
        rb_json_write_u64(json, "id", game->balls[i].id);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

static bool game_init(void *state, rb_app *app) {
    return rb_app_register_command(app, &(rb_command_desc){
        .name = "game.score", .summary = "the current score", .fn = cmd_score});
}

int main(int argc, char **argv) {
    return rb_app_run(&game, argc, argv);
}
```
```sh
./build/debug/bin/blink --listen 7777 &
./build/debug/bin/reborn-cmd 7777 pause "blink.state" "step 10" "blink.state"
./build/debug/bin/reborn-cmd 7777 "step 30" "screen.capture after.png"
printf 'pause\nstep 60\nblink.state\nquit\n' > test.txt      # or a file, one command per line
./build/debug/bin/blink --script test.txt > replies.jsonl
```
Arguments: `rb_command_arg_u32` / `_u64` / `_f32`, and `rb_command_arg_choice` for one of a list
of words (its index); each writes the error and returns false. Reply: `rb_command_reply_get_json`,
then the writer's functions ([json.md](json.md)), or `rb_command_reply_error`, which drops what
was written. Pause state: `rb_app_is_paused`, `rb_app_get_step_index`.

## Decisions
- TCP on loopback polled once per frame, no thread; a client executable (ADR 0022, A1).
- Command-line options passed through `rb_app_run` (B1); text lines in, JSON lines out (C1).
- `argc`/`argv`-style arguments with parsing helpers (D1).
- Replies written with the JSON writer itself; arrays for what has no name (ADR 0064, A2, B1).
- Fixed table (F1); commands at the start of the frame, pause in the engine (G1).
- Engine commands grouped by subsystem, input queued for the next step (ADR 0023, E2, B1).
- `screen.capture` renders its own frame and replies at once (ADR 0024, A1).

## Future work
- The in-game console with the debug UI; console variables; state inspection commands.
- Several clients at once, if agents need it; more than 64 commands with the dynamic array.

## History
| Version | Date | Change |
|---|---|---|
| v0.2.0 | 2026-11-24 | First version: registry, script, local server, `reborn-cmd`, pause and step; Blink's and the sandbox's commands |
| v0.2.0 | 2026-11-26 | `input.*` commands (ADR 0023); engine commands outside the run's control grouped by subsystem |
| v0.2.0 | 2026-11-26 | `screen.capture` (ADR 0024) |
| v0.2.0 | 2026-11-27 | `stats`, `memory.stats`, `renderer.info` (ADR 0025) |
| v0.3.0 | 2026-11-28 | `--script` and `screen.capture` paths in UTF-8 on Windows, the command line's too (ADR 0032) |
| v0.3.0 | 2026-11-29 | The sandbox's `sandbox.goto` (ADR 0034) |
| v0.3.0 | 2026-11-29 | `audio.state`, `audio.tone`, `audio.stall` (ADR 0036) |
| v0.3.0 | 2026-11-29 | `rb_app_register_commands`: a game's table at once, all or none; Blink and Orbit use it |
| v0.3.0 | 2026-12-06 | The registry finds names through a hash map (ADR 0038) |
| v0.3.0 | 2026-12-05 | `audio.volume`, `audio.sounds` (ADR 0036) |
| v0.3.0 | 2026-12-06 | `input.sampling`; `stats` reports the input's age (ADR 0037) |
| v0.3.0 | 2026-12-06 | `audio.capture` (ADR 0036) |
| v0.3.0 | 2026-12-06 | `renderer.vsync`; `renderer.info` replies `vsync` as `on` or `off` (ADR 0039) |
| v0.3.0 | 2026-12-06 | `rb_command_arg_choice`: a word from a list; the `input.*` commands use it |
| v0.3.0 | 2026-12-06 | `thread.stats` (ADR 0040) |
| v0.3.2 | 2026-12-07 | Replies written by the engine's JSON writer; whole floats without an exponent (`160`, not `1.6e+02`) (ADR 0047) |
| v0.4.0 | 2026-12-14 | A long error is cut at a character, with `...`: the reply stays valid JSON |
| v0.4.0 | 2026-12-14 | `reborn-cmd` on Windows sends its lines in UTF-8 |
| v0.4.0 | 2026-12-15 | Replies written with the JSON writer (`rb_command_reply_get_json`), their own functions gone; `targets`, `balls`, `pickups`, `bumpers`, `sounds`, `threads` are arrays (ADR 0064) |
| v0.4.0 | 2026-12-16 | `renderer.info` replies `backend` (ADR 0065) |
| v0.4.0 | 2026-12-19 | The longest line also when it ends in `\r\n`; a number too small for an `f32` is the nearest one, 0 |
| v0.4.0 | 2026-12-19 | The engine's commands listed here, no longer in the main README |
