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
- **Engine commands:** `help [name]`, `status`, `pause`, `resume`, `step [count]` (pauses, runs
  1..100000 steps at once, each with a fresh frame arena), `quit`, `wait <steps>` (scripts only,
  refused while paused).
- **Input commands** (ADR 0023): `input.key <key> <down|up>`, `input.tap <key>`,
  `input.button <button> <down|up> [<x> <y>]`, `input.click <x> <y> [button]`,
  `input.mouse <x> <y>`, `input.wheel <dy> [dx]` queue input for the next step and reply with it
  (`step`, plus `release_step` for a tap or a click, the step after); at most 64 wait at once.
  `input.real [on|off]` ignores keyboard and mouse at once; `input.sampling [late|early]` reads
  the input after the frame's waits or before them (ADR 0037); `input.state` shows the keys and
  buttons down (real or injected), the mouse, real input and what waits. Details in
  [input.md](input.md).
- **Screen commands** (ADR 0024): `screen.capture [path]` renders a frame at once (the game's
  render with alpha 0: the same steps, the same image) and saves it as PNG, by default
  `screenshot-<frame>.png` in the working directory; replies `path`, `width`, `height`, `bytes`,
  `frame`, `step`. Fails while the window is minimized. Details in
  [screen-capture.md](screen-capture.md).
- **Statistics commands** (ADR 0025): `stats` (frames and steps per second, frame, work, update
  and render times and the input's age of the last second), `memory.stats` (tags, arenas, the
  process). Details in [statistics.md](statistics.md). `thread.stats` (ADR 0040): every thread
  alive with its id, whether it runs, its log queue, what its log calls cost; details in
  [threads.md](threads.md).
- **Renderer commands:** `renderer.info` (backend, GPU, present mode, vsync, swapchain, validation
  counts; ADR 0025), `renderer.vsync [on|off]` (ADR 0039: the vsync asked for and the present mode in
  use; with an argument it asks for that vsync, and the present mode follows at the next frame).
  Details in [renderer.md](renderer.md).
- **Audio commands** (ADR 0036): `audio.state` (backend, device, buffer, frames and writes,
  underruns, devices lost, peak, the mixer's counts), `audio.sounds` (the sounds alive and the
  files' formats), `audio.capture [path] [seconds]` (the last seconds played as a WAV, by
  default 5 s to `capture-<frame>.wav`), `audio.volume <db>` (the master), `audio.tone <hz|off>` (the test tone),
  `audio.stall <ms>` (an underrun on purpose). Details in [audio.md](audio.md).
- **Names:** the commands that drive the run, and `stats`, which reports on it, have none
  (`help`, `step`...); every other engine command lives in its subsystem's group (`input.*`,
  `screen.*`, `memory.*`, `renderer.*`); game commands carry the game's prefix.
- **Game commands:** registered in `init`, a table at once with `rb_app_register_commands` (all
  or none) or one with `rb_app_register_command`; names lowercase with
  the game's prefix (`blink.state`). At most 64 commands in all. Each game's README lists its
  own; the main README lists the engine's. The sandbox has `sandbox.clear [<r> <g> <b>]`,
  `sandbox.seed <n>`, `sandbox.goto <hall|area|all>` and `sandbox.state`
  ([sandbox.md](sandbox.md)).
- **Client:** `reborn-cmd <port> <line>...` prints each reply; exit code 0 all succeeded, 1 one
  failed, 2 no game or no reply within 60 s.
- **Not yet:** the in-game console, console variables, several
  clients at once, a hash map for the names.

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
