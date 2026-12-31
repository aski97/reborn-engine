# Architecture

The engine from the outside in: what it sits between, what it is made of, how a frame goes through
it. The details are in the [feature pages](features/README.md), linked under each figure.

## Between the game and the system

![The engine's app layer calls the game, the game calls the engine's functions, an agent sends commands; four places of the engine call the system](architecture/system.svg)

- **The loop is the engine's.** A game has no `while` of its own: it hands over callbacks, and `app`
  calls them when it is time. Inside them the game calls any layer, not only `app`.
- **The system is reached from four places only.** The rest of the engine, and the games, are the
  same code on Windows and Linux.
- **A running game takes commands** from a script or a local connection: an agent plays it, reads
  its state and sees what it draws as a test does.

| Part | Pages |
|---|---|
| The callbacks and the loop | [app](features/app.md) |
| Agents, scripts, tests | [commands](features/commands.md), [replay tests](features/replay-tests.md) |
| What a game is made of | [games](../games/README.md) |

## The layers

![From the top: app; ui and asset; text and command; renderer and audio; platform; image; core. The modules are beside the game, outside the engine](architecture/layers.svg)

A layer includes only those below it, and two on the same row do not know each other: a test checks
it. Where a new file goes: [conventions](conventions.md).

A module is what an ordinary game can do without: a library of its own, linked by the game that wants
it. It uses the engine, and the engine does not know it.

| Layer | Pages |
|---|---|
| `app` | [app](features/app.md), [statistics](features/statistics.md) |
| modules | [tile maps](features/tilemap.md), [localization](features/localization.md) |
| `ui` | [ui](features/ui.md) |
| `asset` | [assets](features/assets.md) |
| `text` | [font](features/font.md), [text](features/text.md) |
| `command` | [commands](features/commands.md) |
| `renderer` | [renderer](features/renderer.md), [vulkan](features/vulkan.md), [camera2d](features/camera2d.md), [screen capture](features/screen-capture.md) |
| `audio` | [audio](features/audio.md) |
| `platform` | [platform](features/platform.md), [input](features/input.md) |
| `image` | [images](features/images.md) |
| `core` | [memory](features/memory.md), [containers](features/containers.md), [strings](features/strings.md), [math](features/math.md), [random](features/random.md), [files](features/files.md), [json](features/json.md), [logging](features/logging.md), [threads](features/threads.md), [clock](features/clock.md) |

## A frame

![The main thread, the GPU, the screen and the audio thread over two refreshes, with a key followed from its press to the screen](architecture/frame.svg)

A light game at 60 Hz with vsync, the default, and three images to draw on, the usual number: the
loop is faster than the monitor, and waits for it.

Frame F, by the numbers in the figure:

| | Who | What happens |
|---|---|---|
| 1 | Main thread, the engine | Starts the frame: empties the memory of the one before, writes the log lines of the audio thread, runs the commands received (pause, step...) |
| 2 | Main thread, waiting | Until the GPU is done with an older frame and an image is free to draw on |
| 3 | Main thread, the engine and **the game** | Runs the steps that are due. In each the engine reads the input and gives the events to the game, then the game updates its state (`update`) |
| 4 | Main thread, **the game** | Says what to draw (`render`). The engine only writes it in a list: there are no pixels yet |
| 5 | Main thread, the engine | Hands the list to the GPU, queues the image for the screen, and starts again from 1 with F+1 |
| 6 | GPU | Runs the list and colors the pixels, while the main thread is already on F+1 |
| 7 | Screen | Shows the image when its turn comes |
| always | Audio thread | Mixes the sounds and fills the device's buffer, outside this order |

- **Why the wait comes before the input:** a key pressed meanwhile is read as soon as the wait ends,
  so waiting does not age it. Two refreshes are left before it is seen: one frame is already in the
  queue. A driver that asks for more images queues more frames.
- **How many steps in a frame:** as many as the time passed asks for. One here, some frames none
  on a faster monitor, several after a slow frame.
- **Why the audio has a thread of its own:** the sound device never waits for a frame. The two threads
  exchange messages through queues, with no locks.
- **Not in the figure:** two threads that work now and then, so that the game does not wait for the
  disk. One writes the files asked for in the background, one a screenshot asked for by an agent.

| Part | Pages |
|---|---|
| The order of a frame, the fixed step | [app](features/app.md) |
| The wait, the images, the end of a frame | [vulkan](features/vulkan.md), [renderer](features/renderer.md) |
| The input, how old it is when drawn | [input](features/input.md), [statistics](features/statistics.md) |
| The audio thread, the queues, the other threads | [audio](features/audio.md), [threads](features/threads.md), [files](features/files.md) |
