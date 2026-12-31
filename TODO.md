# Roadmap

A ladder of small games of our own, simplest first (ADR 0014): engine tasks come from what the
current game needs, and wait in the backlog until one does. "Likely needs" are guesses, not tasks.
Details are in the [ADRs](docs/adr/README.md), the [feature pages](docs/features/README.md) and the
[changelog](CHANGELOG.md). The versions released are at the end.

## v0.5.1 — Livelier games (current)

The three games better in how they play, from playing them, Seedling above all; what each one gets
is chosen when it starts.
- [ ] Seedling evaluated, to choose among the ideas below and find those missing
  - [ ] Studied: other simulators, real gardens and markets, what keeps a player for hours
  - [ ] Reviewed by role: progression and economy, interface, story and setting, the first minutes,
        accessibility
  - [ ] Played by agents as different people would, by keys and images alone; and by real people,
        for what agents cannot tell: whether it is fun
  - [ ] What comes out in one list, by weight: what to add, change or drop
- [ ] A page in the browser to edit Seedling's `tuning.json`, made from its schema: first, as the
      progression below changes most of the numbers
- [ ] Seedling's progression, one economy to balance once
  - [ ] Goals beside the main game, all listed for the player: what is grown, sold, cleared, built,
        how varied the stall is. Not time played, which rewards waiting. The list, and how much fame
        each one gives: to decide
  - [ ] Fame, always on screen: five stars, empty at the beginning, filled by the goals reached. It
        never goes down; a new star is told to the player, with what it brings
  - [ ] Customers few at the beginning, more with each star: time to grow before there is somebody to
        sell to. A larger stall then gives room and more pieces a customer, no longer more customers
  - [ ] Seeds, and perhaps tools, unlocked by a star, others only bought; what is locked is shown in
        the shop with what unlocks it. With the new crops: today there are two to unlock
  - [ ] A garden of v0.5.0 keeps what it has unlocked
- [ ] Seedling, a larger game: ideas still to open, one at a time. Not all in this version: some wait
      until the core of the game is solid
  - [ ] Wood and stone from what is cleared: sold, built with, wood burned as fuel. Trees growing
        back in groups on wild land, never on worked tiles
  - [ ] Land: new lots on the grid of the first three, generated from a seed, different for each
        player, with no end; obstacles of new kinds; each with its climate, so its own crops
  - [ ] Soil that tires, from how real gardens work: looked into further before choosing
    - [ ] The harvests a cell has given are counted: demanding crops use it up sooner, each harvest
          smaller or slower than the last; the same crop again and again tires it more
    - [ ] Brought back by changing crop, by a legume (it gives back nitrogen), by rest under clover,
          by compost
    - [ ] Soil packed down where it is walked on: loosened again with a fork, or paths between the
          beds
  - [ ] Fertilizers of several kinds, each with its effect: more harvest from the same plant, faster
        growth; whether bought or made
  - [ ] The calendar: seasons, more crops, orchards, a greenhouse heated with wood
  - [ ] Weather and events, good and bad, each with its own probability in each season (with the
        calendar): rain, drought, frost, storms, a rare customer. The bad ones are forecast, in time
        to do something; the good ones may come as a surprise
  - [ ] Selling: the market, a shop of one's own, then contracts with businesses (a "level 2", far
        ahead?)
  - [ ] The town: shops for different things, characters who sell, order and look for work
  - [ ] Beyond one farmer: vehicles, to work and to cross a large map; workers hired for a job and
        paid by the month, some specialized (with the calendar)
  - [ ] Animals, and a pool built by the player for those that need one, ducks and fish; water for
        the can too
  - [ ] Also: day and night
  - [ ] The cell to work clicked with the mouse, if it is still awkward by the keys after v0.5.0
        (ADR seedling-0001)
- [ ] Seedling's lots that pay back too, with new crops: the first land alone still earns as much
  - [ ] The menu of the seeds scrolled, when there are more plants than fit beside a cell
- [ ] Orbit, ideas to gather
- [ ] Blink, ideas to choose from
  - [ ] The clear from a higher level
  - [ ] More surprises, new kinds: the solid family's next members (ADR blink-0004), armored,
        moving, one that splits
  - [ ] Themes, each with its own targets, colors and sounds

## v0.6.0 — Tools and gamepads

No new game: what Blink, Orbit and Seedling can already use from the backlog, and the first pieces of
the editor.

**Interface**, first: the debug UI is made with it
- [ ] Containers one inside the other, which measure what they hold and place it (ADR 0079, B3): a
      debug panel changes what it holds all the time, and today a row more in a game's menu means its
      sums made again by hand
  - [ ] Blink's and Orbit's menus and pages, and Blink's shop, moved to them: they look the same
- [ ] More widgets than 32 in a screen (`RB_UI_MAX_WIDGETS`): Seedling's numbers alone are 63
- [ ] Sections that open and close, to find one's way in a long panel

**Debug UI and statistics**
- [ ] Debug UI, immediate mode (rebuilt every frame): panels that any game can open over itself, and
      that the editor will be made of. What it grows into waits in the backlog (see Text and UI)
  - [ ] Reborn's own look, today the sandbox's (`look.c`), inside the engine, its image built into
        the program as the font's is: the tools are drawn over any game, and the engine cannot use
        a module. Not public: a game draws its own. To confirm when the debug UI is designed
  - [ ] Panels
  - [ ] The statistics in a panel any game can turn on, built on the engine's (ADR 0025), drawn after
        the game's `render`
- [ ] Statistics that tell why a frame is slow, not only how slow
  - [ ] Profiler: timed scopes per subsystem and per frame, to see where time goes and find
        bottlenecks (own implementation vs external tool: to decide)
  - [ ] GPU time per frame (timestamp queries)
  - [ ] Per-frame times from the engine (the last frame, or a history of the last N): the sandbox's
        frame-time graph still times its own `render` calls (`hud_record_frame_time`), the same
        interval the loop already measures
- [ ] A panel that changes a game's numbers while it runs, a slider each, and writes them back to the
      project's file, not to the copy beside the executable. On the table that describes Seedling's,
      the only ones in a file; to decide whether that table moves to the engine, and whether the page
      in the browser (v0.5.1) stays

**Trying things while a game runs**
- [ ] In-game console: a command line with the replies next to it (ADR 0022), its input and history
      later shared with the editor's. Whether it shows the log's lines too: to decide
  - [ ] Text input events (Unicode), separate from key events
  - [ ] Text fields, with a cursor: where a character of a drawn text is, and a state for the mouse
        on another widget than the one written in (ADR 0082)
- [ ] Hot reload: a game's asset files watched and loaded again while it runs, images first. From the
      project's folder, not from the copy beside the executable
  - [ ] An atlas's places in a file beside its image, read by the engine, so that the two change
        together: Seedling's are compiled in the game

**Gamepads and actions**
- [ ] Gamepads: buttons and sticks, on Windows and on Linux
- [ ] Input action mapping (bindings to actions): a game asks for an action, whatever key or button
      gives it
  - [ ] Whether the player can change the bindings, in the settings page: to decide
- [ ] Key labels of the current layout, for prompts ("press Z" on AZERTY), or the pad's button; key
      names exist for the US QWERTY positions (`rb_key_name`, `rb_key_from_name`)
- [ ] Moving among widgets with a pad
- [ ] Orbit and Seedling played with a pad; the menus of all three

**Robustness**
- [ ] Crash handling
  - [ ] Catch crashes: unhandled exceptions on Windows, signals on Linux
  - [ ] Write the stack trace to the log and flush it
  - [ ] Minidumps on Windows
- [ ] A game recorded and played again, to reproduce a bug exactly: the seed and each fixed step's
      input written to a file by the game while it is played
- [ ] Follow the default audio device on Windows (WASAPI's device notifications): today a stream
      stays on the device it opened until that one is lost (headphones plugged in, or another output
      picked in Windows' volume menu, are not followed: the game stays silent until restarted)
- [ ] A maximum size per log file: a file grows without limit during a run (a long session at TRACE,
      or a message logged every frame, fills the disk)
  - [ ] Past it the earlier files move by one, as at startup, and a new one opens
  - [ ] Each file starts with the clock anchor line, so it can be read alone

**Sound**
- [ ] Pitch, resampling while playing: the same sound a little different each time, for Seedling's
      tools and Blink's and Orbit's hits

**What the games work around**
- [ ] An arc given by where it starts, which can be empty: a timer. Today an arc is given by its
      middle and no sweep is the whole circle, so Orbit's pickups stop just short of zero and the
      circles hall skips the draw. How to say it, zero being the whole circle: to decide
- [ ] A pivot for a sprite to turn about (a needle about its end, a door about its hinge), measured
      from the center so that zero is the center. The hands of Orbit's clock and the vectors hall's
      needle are placed by their middle, half their length away, worked out by hand; so is a turned
      object of a tile map, which Tiled turns about its top-left corner (the tile maps hall)
- [ ] A rectangle without its border, the same on the four sides: Seedling's pages and the interface
      hall (2.2) cut it a side at a time, five times over
- [ ] A rectangle from the world to window pixels: `blink.state`, the sandbox and Seedling's menu
      convert two corners
- [ ] The interface's unit from the window's width too: it comes from the height alone, so Blink
      counts its legend's letters to fit 4:3 and a narrower window cuts it. A game could rather
      rearrange what does not fit: to decide. Seedling takes the smaller of the two by itself: its
      interface goes by the garden's scale

## v0.7.0 — Hollow

**Hollow** (2D platformer): levels, simple enemies, menus, saves. Likely needs, beyond the engine's
pieces below: AABB physics, raycasts, streamed music, menu UI.

**Engine**, before the game, as with Seedling (see Scene and Editor in the backlog)
- [ ] Game object model
- [ ] Scenes saved and loaded from files
- [ ] A first editor: objects selected, moved, their fields changed, the scene saved and played.
      Whether the levels are drawn in it or in Tiled: to decide
- [ ] Transforms with parent-child relations, if Hollow needs them

## Next games

In order; each gets a version when it starts.

- **Swarm** (2D): thousands of creatures moving as a flock and avoiding the player. Likely needs:
  job system, spatial structure for neighbour queries, performance tests.
- **Gallery** (3D): walk in first person through a room with a few objects and a light. Likely
  needs: 3D math, depth buffer, meshes from files, first-person camera with a locked mouse, basic
  lighting, raycasts (what the player looks at).
- **Archipelago** (3D): a small island to explore, with terrain, shadows and objects to interact
  with. Likely needs: terrain, shadows, 3D physics, transform hierarchies, larger scenes.

## Backlog

### Core
- [ ] Engine-provided entry point (ADR 0011, H3): `reborn/entry.h`; the game only defines a
      function returning its callbacks. When a platform does not start programs from `main`: Windows
      without a console keeps it (ADR 0050, J1)
- [ ] Application (ADR 0011)
  - [ ] Veto on the main window's close ("save before quitting?")
  - [ ] A variable `update` next to the fixed one, if camera or UI need it (C4)
  - [ ] Window events between steps, if a low update rate makes them lag
  - [ ] Tighter frame pacing, if the profiler shows sleeps overshooting (ADR 0009, D4): spin for
        the last fraction of a frame; the Windows timer reused across sleeps
- [ ] Containers that own memory (allocator-aware, ADR 0010)
  - [x] Generational handle pool and index-only ring buffer (v0.1.0, ADR 0007: they own no memory)
  - [x] Hash map, `u64` to `u64` (v0.3.0, ADR 0038): the data in the user's array, the map holds
        its index. The dynamic array settles macros vs `void*` + size in its own ADR
  - [ ] Hash map: iteration, `clear` (keeping the slots), several values per key, each with its
        first user (Swarm may prefer a sorted grid)
  - [ ] Dynamic array: with the renderer's layers, which collect a whole frame; lifts the command
        registry's 64-command limit when a game needs more
  - [ ] String IDs: a type for name hashes and a table back to the text, for logs and debugging,
        with console variables (ADR 0038)
  - [ ] Dense map (a sparse set): a packed array's indices and the hash map kept in step, on top of
        the map (ADR 0038): add, find, and remove that moves the last element into the hole and
        says which one moved, so its user moves only its typed data. When a third user repeats
        that glue (today: the command registry)
  - [ ] Strings beyond `rb_string`'s first functions (v0.4.0, ADR 0068), each with its first user:
        search, splitting and an `f32` read from a part of a text, with the first text parser; a
        string that grows, with text fields
- [ ] Threading beyond the audio thread's needs (threads, atomics and logging: v0.3.0, ADR 0033)
  - [x] Semaphores, inside the engine: a thread that sleeps until it has work (v0.5.0, ADR 0077)
  - [ ] Mutexes and condition variables, when threads must wait for each other (e.g.
        asynchronous asset loading)
  - [ ] Job system (a pool of worker threads), when a game has parallel work (Swarm)
  - [ ] Thread priority and stack size in `rb_thread_desc`, when the audio thread needs them
  - [ ] Our own `printf` subset for log calls on other threads (no lock, no allocation, no
        locale), if `thread.stats` shows `vsnprintf` costing the audio thread (measured: about
        8 µs a cold call in release, 1.2 µs in a burst, under 1% of a 10 ms buffer); deferred
        formatting (the arguments copied, formatted by the main thread) on
        top of it if formatting itself costs too much
  - [ ] The same `printf` of ours in every text, if writing a string inside another
        (`RB_STRING_FMT`, `RB_STRING_ARG`) weighs on Seedling's: `{}` with the type taken from the
        argument (`_Generic`), without losing what the compiler checks in the formats today
- [ ] Thread safety, beyond confinement (ADR 0033: main thread only unless documented)
  - [ ] Decide which public functions must be callable from any thread (event queue,
        allocators...), when a thread needs one
  - [ ] State the guarantee in each function's doc comment
  - [ ] Protection per case (mutex, lock-free, per-thread data: to decide)
- [ ] Configuration separate from code: values hard-coded today (window size and title, log level
      and file, capacities...)
  - [x] A command-line parser for the engine's options (`--script`, `--listen`, `--help`,
        ADR 0022)
  - [ ] Command-line options of the game's own (e.g. `--seed`): an option the engine does not know
        fails the run today. When a game needs one
  - [ ] A config file, in JSON (ADR 0047)
- [ ] Logging (ADR 0008)
  - [ ] Categories with their own level
  - [ ] In-memory history, for the in-game console and the agents (see State inspection)
  - [ ] Writes batched, flushed only from WARN, if logging shows up in profiles (a crash may then
        lose the last lines)
- [ ] Log files, beyond v0.6.0's maximum size
  - [x] At most N files kept, the oldest deleted (v0.5.0, ADR 0076)
  - [ ] A repeated message collapsed into one line ("repeated N times")
  - [ ] The maximum size from the config
- [ ] Chained arena blocks (ADR 0010, B3), inside `rb_arena` without an API change. Only when one
      of these shows up: an arena whose size depends on content with no sensible upper bound
      (editor, mods, long sessions); reservations failing in a real environment (`ulimit -v`,
      Windows job objects); many small short-lived arenas (per asset, per entity), better carved
      from a parent allocator than each reserving address space; a target without virtual memory
      control (WebAssembly, some consoles)
- [ ] Memory follow-ups (`docs/features/memory.md`), each when a bug or a profile asks for it
  - [ ] The call site of each leaked block in the report: per-block records in debug builds
        (ADR 0012, B2), if a tag's name is not enough to find a leak
  - [ ] A failing allocator that fails every allocation from the N-th on, if error paths need a
        lasting out of memory
  - [ ] Decommit above a high-water mark, if an arena's peak holds memory too long
  - [ ] Guard pages, page protections (read-only, executable), large pages
  - [ ] An allocator of our own (free lists, TLSF), if profiling asks for it (ADR 0010)
- [ ] A memory tag per module, which each registers by name at startup, in place of the one they share
      (ADR 0075): the engine still does not know which modules there are. With the second module that
      allocates
- [ ] Random numbers beyond integers, floats in a range and integer weights (ADR 0019, 0042), when
      a game needs them: other distributions (gaussian), weights with decimals, a shuffle bag
      (no unlucky streaks), shuffling, several streams
- [ ] A seed from the system's own randomness: the games and the sandbox take the clock's reading,
      which works and means nothing by itself
- [ ] Error handling: public functions return `bool` and log today; decide whether callers need
      error codes to react (missing vs corrupt file, out of memory), and how they are named
- [ ] Fatal errors shown to the player beyond Windows' box at startup (ADR 0050, K1)
  - [ ] On Linux: X11 has no box; a window of ours needs the renderer, often what failed
  - [ ] While playing (the GPU lost): the game stops drawing and only the log knows

### Profiling and performance
- [ ] Resource usage
  - [x] Memory by tag: current, peak, allocation count per subsystem (ADR 0012, v0.1.0), logged at
        the end of the run
  - [x] Frame statistics: fps, frame time (average, 99th percentile, worst), work, update and
        render time (ADR 0025, v0.2.0)
  - [ ] Process CPU and memory from the OS
    - [x] Resident memory and its peak (ADR 0025, v0.2.0)
    - [ ] CPU time, if a game's performance work needs it
  - [ ] GPU, beyond the memory of our allocations (v0.5.0), when a game's performance work
        needs it
    - [ ] The heap's usage and budget (`VK_EXT_memory_budget`, where the driver has it)
- [ ] The statistics exported: JSON lines for LLMs, trace format for external viewers
- [ ] Performance tests for data structures (handle pool, ring, future containers): `bench/`
      executable (ADR 0004), release build, timings not pass/fail (timer and approach to decide)
  - [ ] Our code against the C standard library it replaces (string library, sort), on both
        platforms (UCRT on Windows, glibc on Linux): median of many runs after a warm-up, results
        kept alive so the compiler cannot drop the work, JSON output to compare before and after

### Platform
- [ ] More platforms
- [ ] Wayland backend, selected at runtime next to Xlib (only if XWayland falls short, ADR 0006)
- [ ] Relative mouse motion with a locked, hidden cursor (raw input / XInput2), for first-person
      cameras
- [ ] Mouse
  - [ ] Enter/leave events
  - [ ] Cursor shape
- [ ] Window commands (ADR 0006, G3)
  - [ ] Set size
  - [ ] Minimize
  - [ ] Maximized as a state
- [ ] Window icon beyond creation (ADR 0070). When a game needs it
  - [x] Icon at creation, at several sizes (v0.2.0)
  - [ ] Changing it after creation (`rb_window_set_icon`)
  - [ ] New sizes when a window moves to a monitor with another scale
- [ ] Win32 modal loop: the game freezes while a window is dragged or resized (the loop clamps
      the frozen time, ADR 0011; running during the drag needs a timer or a window thread)
- [ ] Linux parity
  - [ ] Xlib error handlers (default ones exit the process): log X errors instead of exiting
  - [ ] Titles like on Windows: UTF-8 validation and length limit (Xlib passes bytes as-is)
  - [ ] HiDPI: read the desktop scale (`Xft.dpi`) if logical units must differ from pixels
- [ ] The other triggers of ADR 0006 (*When to revisit*), each when it shows up: XCB if Xlib's
      round-trips become measurable, `_NET_WM_STATE_HIDDEN` for a window manager without
      `WM_STATE`, XKB key names for an X server without evdev keycodes, a larger event ring or
      another overflow policy if events are lost, a larger window pool

### Rendering
- [ ] Rendering without a window (ADR 0013, K): for tools (asset baking, thumbnails), golden-image
      tests and CI machines without a display
  - [ ] `rb_renderer_startup` accepts a NULL platform: a device without surface or swapchain
  - [ ] A null platform (no windows, no display), next to the null renderer (ADR 0065): when a tool or
        a test must run where no window can open
  - [ ] Drawing to offscreen images
  - [ ] Captures read the offscreen image, which also covers GPUs whose window images cannot be
        copied (ADR 0024, B2)
- [ ] GPU override: choose the device by name or index (config or environment), e.g. to test the
      integrated GPU of a laptop or force lavapipe (ADR 0013, L3)
- [ ] `rb_renderer_draw_sprites(renderer, sprites, count)`: an array of `rb_sprite` in one call,
      when a game keeps its sprites in arrays
- [ ] Polygons and lines as triangles from the CPU (fans, strips) in a vertex buffer: any convex
      polygon, thick lines, polylines (ADR 0029, A3): vertices beside the batches' instances,
      with a pipeline of their own (ADR 0072). When a game needs a shape that is not a quad.
      Their edges come out in steps until turned sprites get antialiasing (below). Who goes without:
      Blink's hourglass, its slopes a staircase of strips; Orbit's star, two squares that overlap,
      right only while opaque (not convex: its points as triangles); the sandbox's curves, rows
      of dots
- [ ] Antialiased edges for turned sprites and polygons: one sample per pixel turns every edge off
      the pixel grid into steps (ADR 0029). Multisampling (several samples per pixel, then a
      resolve) vs coverage computed at a quad's edges in its shader, as circles do and sprites with
      rounded corners or a border (ADR 0063), to decide; when a game shows turned quads large enough
      to see the steps
- [ ] Circle fields, when a game needs them (ADR 0029): round arc ends (its collisions then need
      them too), a texture, an outline
- [x] Draws cut to a rectangle (a clip) (v0.5.0, ADR 0089)
  - [ ] Clips one inside the other, their meeting worked out by the engine: with panels inside panels
        (the editor's)
- [ ] Several draws faded as one: each fades alone, so what overlaps shows through (Blink's targets
      as they go), and Orbit fades its ring by painting the background over it. Needs the offscreen
      images above; whether the flaw is worth their cost: to decide
- [ ] A camera as large as its viewport, its zoom in pixels a unit: Blink's icons in the title's
      pages, the gallery and Seedling's garden rebuild one from the window's size at each use
- [ ] Bindless textures (ADR 0072, B2): every texture in one array bound once a frame, its index in
      each shape's record, so that another texture no longer ends a batch. With Gallery, whose
      objects have textures of their own; earlier if texture changes bring a game near 1000
      batches (`stats`), about 1 ms
  - [ ] Vulkan's descriptor indexing, optional: checked at startup; what to do on a GPU without it,
        to decide
  - [ ] More textures than a shader may have the ordinary way (200 on common integrated GPUs, we
        allow 256)
- [ ] GPU memory block allocator (ADR 0017, B2). Why it will be needed: today every texture and
      buffer has its own allocation; Vulkan guarantees only 4096 alive at once (many Windows
      drivers allow exactly that), each allocation is a slow call into the OS kernel (a stutter if
      done mid-game), and drivers may round each one up to a large granularity, wasting memory on
      small resources. Blink's handful of textures is far from that; hundreds of sprites, glyph
      pages, per-frame vertex buffers and later meshes are not. When a game has
      hundreds of textures (Seedling has a few), or the live allocation count nears the cap
  - [ ] A few large `vkAllocateMemory` blocks (e.g. 64 MiB) per memory type
  - [ ] Carved into the resources' allocations by our own code: offsets, alignment,
        `bufferImageGranularity` between buffers and images sharing a block
  - [ ] Allocations returned to the block when freed
- [ ] Texture uploads without a stall (ADR 0017, C2): a persistent staging buffer, copies recorded
      into the frame instead of a submit and wait each. With asynchronous asset loading /
      streaming
- [ ] Deferred texture destruction (ADR 0017, G2): queued until the frames in flight that may use
      it are done, instead of waiting for the whole GPU. With streaming
- [ ] Mipmaps, when sprites are drawn much smaller than their pixels (ADR 0017: none today).
      With the first game whose art is smooth
- [ ] Texture formats other than RGBA8 sRGB (single-channel font atlases, linear data): when
      memory or a feature needs them (ADR 0017, F3)
- [ ] Layers: today the call order is the layer order, enough for a map, characters and an interface.
      When a game cannot draw in order (ADR 0072, C3)
  - [ ] The whole frame's shapes collected, no longer the open batch alone: a dynamic array (see
        Core)
  - [ ] Each draw tagged with a layer (background, world, HUD, menus)
  - [ ] Each layer with its camera
  - [ ] Drawn in layer order whatever the call order
  - [ ] Our own sort (e.g. radix on layer and depth keys) instead of `qsort`, which calls a
        function through a pointer on every comparison; benchmarked against it
- [ ] Low-resolution pixel-art rendering: every game pixel a perfect square (ADR 0021). When a
      game wants that look; Seedling does without (ADR seedling-0001, F)
  - [ ] The whole frame (world, HUD, text) drawn into an offscreen image (e.g. 320x180), shared
        with rendering without a window
  - [ ] Enlarged by a whole factor onto the window
  - [ ] The size drawn at, given to `render` by the engine: the sandbox and the games read the
        window's today (`rb_app_get_window_pixels`), which the offscreen image would make wrong
- [ ] An image cut in nine whose sides and middle repeat instead of stretching (ADR 0084): with the
      first frame that has a pattern there (planks, a rope). More quads, or a shader: to decide
- [ ] An animation player over `rb_animation` (ADR 0071): the animation playing and its time kept,
      those that end, one cut short by another, events on a cell (a blow lands on the third).
      Whether a change of animation keeps the step, and the same one asked again starts over: to
      decide. With Hollow
- [ ] Rotation beyond sprites (ADR 0027), when a game needs it (ADR 0016)
  - [ ] Matrix multiplication
  - [ ] Camera rotation
- [ ] A color of their own for the camera's bars, where the window's aspect differs from the
      design area (today the clear color shows there). When a game wants it
- [ ] The game's name in `VkApplicationInfo` (drivers use it for per-game profiles), from its
      config
- [ ] Vulkan host allocations through `rb_allocator` (`pAllocator`), if tracking needs them
      (ADR 0013)
- [ ] A shorter present queue (ADR 0037, A4): `max_queued_frames` in `rb_renderer_config`, by
      waiting for the previous frame to be on screen (`VK_KHR_present_wait`) where the driver has
      it, never by removing images; today's queue elsewhere. With a game where the feel of direct
      control matters (Hollow, the Gallery's mouse look), or when the input's age shows a queue
      that weighs. Then, perhaps, reading the input just before the vertical blank (A5)
- [ ] How late the picture on screen is, measured: Blink forgives a click 35 ms (`hit_grace`), a
      number set by hand for every monitor and vsync mode (ADR blink-0001). How much to forgive
      stays the game's; the number would enter the rules as data, so that replays hold. If it can be
      measured on every driver: to see
- [ ] Device lost: today the renderer logs it and stops drawing (ADR 0013); recreate the device
      and every GPU resource if a real driver reset shows up
- [ ] 3D

### Assets
Where a game's assets live, whole files, paths from the executable's folder and UTF-8 paths came
with Orbit (v0.3.0, ADR 0032).
- [ ] File system layer beyond that, each when its feature comes
  - [ ] Directory listing, when a game loads files it does not name in code (levels, mods)
  - [x] Creating a folder: under the saves root, by the write that needs it (v0.3.2, ADR 0046)
  - [x] Writes forced to the disk (`fsync`, `FlushFileBuffers`) (v0.3.2, ADR 0046)
  - [ ] Writes that skip the flush, when a tool writes many files: a descriptor field whose zero
        keeps the flush (ADR 0046)
  - [x] A root for the saves (`%APPDATA%`, `~/.local/share`) (v0.3.2, ADR 0046); the settings
        are there too (ADR 0085)
  - [ ] Reads on the OS's own calls (`CreateFileW`/`ReadFile`, `open`/`read`) instead of stdio,
        for streamed music and asynchronous loading (below)
  - [ ] Assets deleted from `assets/` removed from `bin/` too (a clean build does it today), if a
        stale file ever misleads
- [ ] PNG files of 16 bits a channel, reduced to 8, and interlaced ones (ADR 0069, B3): refused with a
      reason today. When a game's art comes that way and cannot be saved again
- [ ] JSON beyond saves (ADR 0047), each when its feature comes
  - [ ] Comments and trailing commas (JSONC), when a file written by hand needs them:
        Seedling's numbers do not, and a tool that writes the file again would lose the comments
  - [ ] A writer that grows, when a document passes a fixed capacity (a level editor's)
  - [ ] Members found through a hash map, if objects with hundreds of keys appear
- [ ] Assets given back by groups ("level 1"), when a game has levels (likely Hollow): what two groups
      share stays until the last of them goes (ADR 0074, C3)
- [ ] Asynchronous loading on the job system (see Threading)
- [ ] Hot reload of shaders: embedded in the engine today, they become `.spv` files next to the
      executable (ADR 0015, E2)
- [ ] Asset baking
  - [ ] Source files converted into engine-ready formats at build time
  - [ ] Packed into one archive for release builds (format to decide)

### Tile maps
The module's interface is decided whole (ADR 0075): most of these are a case added in the reader,
refused with its reason until then; the others are new calls or fields.
- [ ] Tilesets in files of their own (`.tsj`), shared by a game's levels. With Hollow
- [ ] Groups of layers, their offset, opacity and visibility passed on to what they hold. With Hollow
- [ ] A layer's offset, tint, parallax and blend mode; image layers, for backgrounds. With Hollow
- [ ] Properties of the map, layers, tiles and objects: typed getters with a default; the class of a
      map, a layer or a tileset. With their first user (a lot's price, a solid tile)
- [ ] A tile's own data: class, collision shapes. With Hollow
- [ ] Objects of other shapes: ellipses, capsules, polygons, polylines, tiles, text; an object's
      opacity; templates (`.tx`). With Hollow's enemies and areas
- [ ] The cells encoded as base64, with zlib or gzip (the inflate is there); zstd needs a decoder.
      When a map is large enough for its file's size to matter
- [ ] A tileset's transparent color, tiles drawn at the grid's size, other orders of the cells
      than right-down: when a map needs them
- [ ] A world point's cell: when a game needs the map's own (Seedling's rules have their grid)
- [ ] Where the map is in the world, in the drawing's description, when a game moves one
- [ ] Infinite maps, their cells kept in blocks; tilesets of separate images; isometric and
      hexagonal orientations: when a game's map needs them
- [ ] Several maps side by side (Tiled's `.world`), with a second area (Seedling's greenhouse)
- [ ] Animated tiles listed out of order sorted in less than quadratic time: when a game opens maps
      that are not its own (100,000 of them take seconds; Tiled writes them in order)

### Audio
The device, the mixer, WAV files and sound effects come with Orbit (v0.3.0, ADR 0036).
- [ ] Choosing the output device (a list, a name in the config), with a game's settings menu
- [ ] ALSA backend, for Linux systems without a sound server, if a user needs one
- [ ] PulseAudio: the name and the buffer of the device the sound was moved to (headphones plugged
      in): `audio.state` and the underruns keep those of the opening. A backend cannot tell of a
      change while it plays: with the default device followed on Windows, which needs the same
- [ ] A test of a sound server that stops while playing, by hand until then: a PulseAudio server of
      its own with a null sink, its process stopped (`SIGSTOP`) or its sink suspended, then resumed;
      when the build container has a sound server
- [ ] Groups inside others, or paused as a whole, when a game has sounds enough to need it
- [ ] Pan: where a mono voice sits between the speakers, when a game places its sounds
- [ ] A limiter instead of the hard clamp, if a game's mix is heard distorting (`clipped`)
- [ ] Voice priorities, and a short fade for a voice whose place is taken (today a cut, a click),
      when a game runs out of its 32 voices
- [ ] Music, streamed from disk, when a game's does not fit in memory (likely Hollow)
- [ ] A faster resampler, if loading shows up at a game's startup: four partial sums in the inner
      loop (each addition waits for the one before), or SIMD; about 5 ms a second of mono sound from
      44.1 kHz in release today
- [ ] A public WAV decoder (`rb_wav_decode`), for sounds from memory, when a game has one
- [ ] Sounds started at their step's time: `step N` runs N steps at once, so their sounds start in
      the same block and a capture does not sound like play. A play stamped with its step, delayed
      by the audio thread accordingly, when an agent's check of sound needs it
- [ ] The capture ring only when commands are on (`--listen`, `--script`): 3.8 MB and a copy a
      block in every game today, when a game's memory or a profile asks

### Text and UI
- [ ] Text layout beyond lines of glyphs (ADR 0021). When a game shows paragraphs (dialogue,
      menus' descriptions)
  - [x] `\n` lines, each aligned on its own; measuring (v0.2.0)
  - [ ] Colors per character
  - [ ] `rb_text_drawf`, if formatting numbers repeats everywhere
- [ ] Turned text: a rotation in `rb_text_style`, each glyph's center turned about the anchor and
      the glyph by the same angle (sprites, ADR 0027). When a game writes at an angle
- [ ] UI scaled from a reference resolution, with elements anchored to the window's edges and a
      continuous scale (ADR 0021): with smooth TrueType text, whose pixels stay even at any scale
      (likely Hollow's menus)
- [ ] A HUD's context (renderer, font, scale, anchors) in one struct, when a game's menus need a
      layer of UI (ADR 0031, likely Hollow)
- [ ] TrueType fonts, own parser and rasterizer (ADR 0018): a new glyph source feeding the
      existing packer (`rb_font_create_ttf`, a size in pixels). With the first game showing text
      at several sizes or smooth text (menus: likely Hollow)
  - [x] The glyph source interface and the shelf packer (v0.2.0)
  - [ ] The `.ttf` file embedded at build time, or read through the file system layer
  - [ ] Tables `cmap`, `loca`, `glyf`, `hmtx`
  - [ ] Quadratic curves flattened to lines, coverage per pixel
  - [ ] The packer sorted by height, for TrueType's varied glyphs
  - [ ] Hinting and kerning, later
- [ ] Glyphs beyond ASCII
  - [x] Strings decoded as UTF-8, a missing or broken character shown as the missing glyph
        (ADR 0021)
  - [x] A codepoint to glyph map behind `rb_font_get_glyph`: a sorted table (ADR 0092)
  - [x] From an image: a field that lists its characters (ADR 0092)
  - [ ] In the builtin font, or from TrueType
  - [ ] Right-to-left scripts and shaping, much later
- [ ] Debug UI and widgets, beyond v0.6.0's
  - [x] Buttons: the behavior in the engine, the look in each game (v0.3.3, ADR 0052)
  - [ ] More widgets on that behavior, each with its first user
  - [ ] The same border taken off the four sides of a rectangle: three times by hand in Seedling, once in
        the sandbox
  - [ ] More of the panels that scroll (ADR 0090), each with its first user: one that opens on a row
        out of view (a shop on what was chosen last), Page Up and Down and the arrows on a long text,
        contents dragged by a finger, each of two bars lit by itself, a panel inside another
    - [ ] Disabled rows out of view reached by the keys alone: the arrows pass over them, so the
          panel never gets there. Seedling's shop does not need it, as what costs too much is not
          disabled there: with v0.6.0's interface
  - [ ] Value inspection

### Collision
Detection: do two shapes touch, where, in which direction. What happens then (a bounce, a point, a
lost life) is the game's rule. Whether two shapes touch has one right answer, so the tests belong
here (ADR 0061); when each comes is said below.
- [ ] Shapes and the tests between them (one function per pair vs a shape type: to decide in its
      ADR)
  - [x] Point in rectangle: `rb_rect_contains` (v0.3.3)
  - [ ] Box against box: with its first user (Seedling's walls are a grid and need none)
  - [ ] Point in a turned rectangle (a click on a turned sprite, ADR 0027): the point turned back
        by the sprite's angle about its center, then point in rectangle. When a game clicks
        turned things
  - [ ] Circles, and the tests between them and with boxes: Orbit's live in its rules (v0.3.0), a
        moving circle against a still one, from inside and outside; Blink's, a bomb's circle
        against the targets' boxes, in its own. When a third game needs them
  - [ ] Contact data for the response: normal and penetration depth
- [ ] Raycasts: the first shape hit by a ray (origin, direction, maximum distance), with distance,
      point and normal. With Hollow (ground under the feet, enemies' line of sight) or Gallery
      (what the player looks at or clicks in 3D)
- [ ] Moving shapes without tunneling: a fast shape tested along its whole path in a step, not
      only where it ends (swept tests). When something passes through a thin obstacle (likely
      Hollow's platforms)
- [ ] Broad phase: a grid or a tree that skips pairs far apart, instead of testing every pair.
      With Swarm (the spatial structure for neighbour queries)
- [ ] AABB physics: velocity, gravity, boxes pushed out of what they enter. With Hollow
- [ ] 3D shapes and queries (spheres, boxes, capsules, rays), with Gallery or Archipelago

### Scene
- [ ] Game object model: ECS vs object hierarchy vs plain arrays per type (to decide in its ADR)
- [ ] Transforms with parent-child relations, if the model needs them
- [ ] Scenes saved and loaded from files (needs serialization)
- [ ] Serialization: one mechanism for scenes, save games and config (saves are JSON, ADR 0047;
      the scenes' format to decide): a struct's fields described once, instead of a getter and a
      write per field

### Editor
Needs the debug UI (v0.6.0), the game object model and scene serialization; a first one comes with
Hollow (v0.7.0), whose levels are painful to write by hand.
- [ ] Editor mode and play mode
  - [ ] Built into the game's executable (debug builds only) vs a separate editor executable
        loading the game as a DLL (see game code hot-reload): to decide
  - [ ] The game starts in one or the other and switches at run time (e.g. a key)
  - [ ] Editor mode: the simulation paused (the commands' pause exists, ADR 0022), the world
        explored and changed
  - [ ] Play starts the game from the edited scene; going back restores the scene as it was
        before play (a snapshot through serialization)
- [ ] Free editor camera, independent of the game's
  - [ ] 2D: pan by dragging, zoom with the wheel
  - [ ] 3D: fly with the mouse (needs relative mouse motion)
- [ ] Selection and editing
  - [x] Screen-to-world and world-to-screen conversion (ADR 0016)
  - [ ] Pick objects with the mouse (a point query in 2D, a raycast in 3D; see Collision)
  - [ ] Move them with handles (gizmos)
  - [ ] Edit their fields in a panel (needs type information for the fields: reflection, to
        decide)
  - [ ] Undo/redo
- [ ] Scenes and objects from the editor
  - [ ] Scenes created, saved and loaded
  - [ ] Objects created, duplicated and deleted
- [ ] Interfaces edited in the editor: widgets and panels moved and resized on the screen. Today their
      places are in the code: they would be read from a file, its format to decide; with v0.6.0's
      containers
- [ ] Commands from the editor (ADR 0022); shares the in-game console's input and history (debug
      UI)
  - [x] The registry lists every command, engine and game, with usage and summary (`help`)
  - [ ] A menu of the commands, run with a click
  - [ ] A field to type a command line, with the replies shown next to it
- [ ] The modules listed and searched in the editor, from a manifest in each one's folder: name,
      description, tags (`2d`, `maps`...). `modules/` stays flat: a module may have several tags.
      The format to decide, with the list

### LLM and automation tooling
Agents read the JSON lines log, `ctest`'s JUnit report and `compile_commands.json`; with the
commands they pause and step a running game, ask it for its state and play it with injected input.
With `screen.capture` they see what it draws. The command system, input injection and screen
capture are in v0.2.0 (driving Blink from an agent); these build on them.
- [ ] A page for agents listing commands, variables and output formats, linked from `CLAUDE.md`
  - [x] Commands and their replies: `docs/features/commands.md`, linked from `CLAUDE.md`
  - [ ] Console variables, when they exist
- [ ] Command server (ADR 0022)
  - [ ] Several clients at once, if agents need them (one at a time today)
  - [ ] Replies on stdout without the `\r` the Windows C runtime adds in text mode
  - [ ] Lists longer than a reply (16 KiB): `audio.sounds` fails from about 90 sounds loaded from
        files, of the 256 allowed, when a game has that many
- [ ] Console variables: named, typed values (speeds, toggles, log levels)
  - [ ] Read and set by command
  - [ ] Vsync among them, through `rb_renderer_set_vsync` (ADR 0039)
  - [ ] Listed with their current value
  - [ ] Loaded from the config file, later
- [ ] State inspection: engine and game state as JSON
  - [x] `status`: frame, step, pause, game time, window (ADR 0022)
  - [x] `input.state`: keys, buttons and mouse as the engine sees them (ADR 0023)
  - [x] A game's own state (`blink.state`)
  - [x] Frame timing: `stats` (ADR 0025)
  - [x] Memory per tag, the arenas, the process: `memory.stats` (ADR 0025)
  - [x] The GPU and the swapchain: `renderer.info` (ADR 0025); textures and buffers with v0.5.0
  - [ ] Recent log lines (needs the log's in-memory history)
  - [ ] Objects and their fields, later
- [ ] Unattended runs: a scenario run in CI or Docker
  - [x] A script ends the game with `quit`, replies on stdout (ADR 0022)
  - [ ] `--frames N`, without a script
  - [ ] An exit code that reflects warnings, errors and leaks
  - [ ] A summary (frames, warnings, errors, leaks) as the last JSON line
  - [ ] No display needed (needs rendering without a window, see Rendering)
- [ ] Record and replay: a run reproduced exactly, e.g. a bug
  - [x] A deterministic simulation: seeded random number generator (ADR 0019), fixed step
        (ADR 0011)
  - [x] The injection queue, which replays through with real input off (ADR 0023)
  - [x] A session's commands played back from a file (the replay tests, ADR 0055)
  - [ ] A generator's state saved and restored, if a replay starts mid-run
- [ ] Real input off from the first frame (`--no-real-input`), if the frames before an agent's
      first command ever matter (ADR 0023, F2: a command today)
- [ ] `help <group>` (`help input`): the commands of a group, when the list grows past a screen
      (ADR 0023, E2)
- [x] Golden-image tests: captures compared with reference images (the replay tests, ADR 0055)
  - [x] Captures (`screen.capture`, `rb_renderer_get_captured_image`, ADR 0024)
  - [x] Comparison with a tolerance, since drivers may round differently
  - [x] A session of the sandbox too, for the engine's parts no game uses (ADR 0055)
- [ ] Faster captures, if agents take many: the PNG filter choice and DEFLATE are about 0.1 s for a
      1600x900 frame in release, up to 1 s in debug (`screen-capture.md`)
  - [x] Encoding on a thread, from a connection (v0.5.0)
  - [ ] Dynamic Huffman codes, if file sizes matter

### Testing
- [ ] Framework (ADR 0004)
  - [ ] `longjmp`-based `RB_REQUIRE` and an `RB_ASSERT` handler hook, to test that asserts fire
  - [ ] Automatic setup and teardown, when calling the fixtures of `tests/support/` by hand is not
        enough
  - [ ] ULP-based float comparison
  - [x] Float, vector and rectangle comparisons in the framework, no longer copied into the tests
- [ ] Integration tests for platform and renderer
  - [x] Tests that open a window, start the renderer and run the app (`tests/app/`, renderer
        tests)
  - [x] Captured pixels checked by GPU tests (ADR 0024)
  - [x] On Linux too, under Xvfb with lavapipe in the container (ADR 0054)
  - [ ] With Vulkan in Windows' CI (lavapipe from mesa-dist-win), when an error escapes that only
        Windows with Vulkan shows, or someone works without a Windows PC (ADR 0054, B1)
  - [ ] Offscreen render (see Rendering)
  - [x] Golden images (see LLM and automation tooling)
- [ ] Fuzzing with libFuzzer, beyond the PNG and QOA decoders (v0.5.0): the other parsers, the
      containers
- [ ] Code coverage with Clang source-based coverage (`-fprofile-instr-generate`, `llvm-cov`)
- [ ] Tests that open a window show it on screen (`ShowWindow` is unconditional): a hidden-window
      option in the window config (alternatives and decision in an ADR; also lets a game show its
      window after the first frame), or render offscreen (see Rendering)
- [ ] CTest labels
  - [ ] `unit` / `window` on discovered tests (the runner reports them in `--list`):
        `ctest -LE window` is the quick loop
- [ ] Find why `vulkan_renderer.textures_fill_every_slot` is slow: 5 s on 2026-11-24 (each other
      Vulkan test ~1.2 s); on 2026-11-26, on Windows, 0.9 s serial but 7.4 s with `-j8`; on
      2026-11-27, 10 to 15 s in a full run, and once past the 60 s timeout in
      `ctest -R "app_run|renderer" --repeat until-fail:20`: under load its 257 uploads (a submit
      and a fence wait per texture) took up to 1.8 s each. On 2026-12-13, eight tests at a time:
      8 to 11 s on Windows, about 1.5 s on Linux (lavapipe), so the time is in the Windows driver
      or system, not in our code alone
- [ ] One Vulkan device per suite (one process per suite) if the window tests stay slow after the
      above: about 50 tests start instance, device and swapchain from scratch (21 s of the 32 s
      serial run on Windows, 2026-11-26); trades away per-test isolation
- [ ] Runner
  - [ ] Patterns for `--run` (`'arena.*'`), which takes one exact name today: a suite in one
        process, quickest to debug
  - [ ] Time per test in its output (`[ OK ] arena.x (12 ms)`)
  - [ ] The slowest tests at the end
  - [ ] `--shuffle <seed>` (PCG32) to expose tests that depend on global state left by others
        (e.g. the log); when tests share a process (suite-level device, filter)
- [ ] `RB_SKIP(reason)` mapped to CTest's `SKIP_RETURN_CODE`: a test without a GPU or display is
      reported skipped, not passed or failed. When a machine without them runs the tests often; the
      CI leaves the window tests out by name, as a skip would hide a broken driver (ADR 0054)
- [ ] Fail a test that leaks, through the tracking allocator (ADR 0012); when more tests start
      checking leaks by hand

### Build, CI and tooling
- [x] Run `scripts/linux-build.sh` end-to-end on a Linux host (the CI does)
- [ ] Setup scripts (ADR 0051)
  - [ ] `setup.ps1` run on a clean Windows to the end: the first try installed everything, then Smart
        App Control blocked the linker
    - [x] Smart App Control recognized before installing
  - [ ] Fedora and Arch in `setup.sh`, when someone needs them
  - [ ] A Vulkan SDK older than 1.3 refused with a clear message: neither the scripts nor CMake look
        at its version (`find_package(Vulkan 1.3 ...)`)
- [ ] Release packaging, beyond the portable packages (ADR 0050)
  - [ ] The Linux packages played by the CI before a release (the replay tests' sessions): they are
        another build than the tested one; by hand until then
  - [ ] Packed assets (one file instead of a folder), when a game's assets grow
  - [ ] The Windows packages signed, when the games go to other players: Smart App Control can block
        programs that are not (SignPath Foundation or a Certum certificate, to approve)
  - [ ] Installers, later (an external tool, to approve)
- [ ] Game code hot-reload as a DLL, loaded by an executable that stays open. To decide together with
      the editor's (a separate executable would load the game the same way)
  - [ ] Where the one copy of the engine lives, shared by the executable and the game's code: the
        engine as a DLL (the option `REBORN_SHARED`, removed by ADR 0066, comes back) or inside the
        executable, which exports its functions

### Documentation
- [ ] Feature pages and ADRs beside the API reference (v0.5.0), when GitHub's own pages are not enough

## v0.5.0 — Seedling (released 2026-12-31)

- [x] The first release drafted by the CI, v0.4.0: read, published, linked from the README

**Seedling** (2D, top-down; ADR seedling-0001): a relaxed simulator. Walk a character around a tiled
garden, plant, water, harvest and sell; the money buys better tools, more land, sprinklers. One
garden: no scenes to go between.
In order: the engine's pieces first, then the game, from its first step with its own art and map;
the interface before the shop and the game's screens. So nothing is made to be replaced. What is
decided before the code gives the engine Seedling's real files to work on; each piece is tried in
the sandbox.

**Before the code**
- [x] The rules, on paper (ADR seedling-0001): played only once the engine's pieces are there, they
      are thought through first
- [x] The style: pixel art, tiles of 16x16, the camera at a whole zoom (ADR seedling-0001)
- [x] The art, drawn and not shapes in code: two of Kenney's sheets (CC0) and one of our own in their
      style, in `games/seedling/assets/`. A dying plant is a tint until it proves hard to tell
- [x] A first map of the garden, `maps/garden.tmj`, for Tiled, an external editor: the ground, what is
      solid, what covers the character, the named places

**Engine**
- [x] Vulkan's synchronization validation, on wherever validation is: a missing barrier is an error in
      the tests and in debug builds, on any GPU
- [x] Images read from PNG files, for textures and icons (ADR 0024, 0069, 0070)
  - [x] CRC-32 and Adler-32 (`core/checksum`), zlib framing (`compression/`), with the PNG writer
  - [x] An inflate for stored and fixed-Huffman blocks, in `tests/support/`
  - [x] The inflate moves into the engine, with dynamic Huffman codes (what other encoders write)
  - [x] PNG chunks read, palettes included (Kenney's sheets), and the writer's filters run backwards
  - [x] Byte readers and writers shared by the file formats (little-endian for WAV, big-endian for
        PNG)
  - [x] Fuzzing of the decoder with libFuzzer (`-fsanitize=fuzzer`)
  - [x] Premultiplied alpha for textures: with straight alpha, linear filtering blends the color of
        transparent pixels into a sprite's edge (dark fringes)
  - [x] A window's icon from the program's files, no longer drawn in code (ADR 0070)
- [x] Sprites from sheets (ADR 0071)
  - [x] A texture's size asked of the renderer
  - [x] Placed by its center, as circles are
  - [x] Flipping, horizontal and vertical (a character facing left)
  - [x] Where a cell of a sheet is, and which one an animation shows at a time
- [x] Batched 2D renderer: the shapes alike in a row in one draw call (ADR 0072). What it grows
      into waits in the backlog: bindless textures, layers, polygons (see Rendering)
  - [x] Sprites, sprites with edges and circles as instances, a record each
  - [x] Another texture, kind of shape or space ends a batch; the order stays that of the calls
  - [x] Draws and batches in the statistics
  - [x] The sandbox's overview shows every hall's contents
- [x] The renderer's resources in `renderer.info`: textures and buffers, how many and their GPU
      memory (ADR 0073)
- [x] Asset manager, as small as the games need it (ADR 0074). Assets given back by groups wait in
      the backlog (see Assets)
  - [x] Images and sounds by the handles that exist, `rb_texture` and `rb_sound`
  - [x] Loaded once and shared, kept until the end of the run
  - [x] What is loaded, in a command and in a hall of the sandbox
  - [x] Orbit's and Blink's lists of sounds move to it (each game loaded its WAV files by hand)
- [x] Maps made with Tiled, read from its JSON (ADR 0075): the first module, `modules/tilemap/`.
      What it does not read yet waits in the backlog (see Tile maps)
  - [x] Modules in CMake: a library a game asks for, which the engine never includes
  - [x] The area of the world a camera shows; the gallery's own sum replaced by it
  - [x] The map's images from the asset manager, their paths turned from the map's folder to the
        assets' (`../images/a.png`)
  - [x] Layers of tiles, their cells flipped too; only what the camera shows is drawn
  - [x] The map's objects (a point or a rectangle, a name): where the character starts, the well,
        the stall, the plots for sale. What each one means is the game's
  - [x] What is not read yet refused, with the reason
  - [x] The sandbox's hall: a copy of Seedling's garden, the area shown, the cells drawn
- [x] `RB_ASSET_KIND_*` and `RB_TILEMAP_LAYER_KIND_*` without the `KIND_`, as the rule on names wants
      (ADR 0057): before the release, after which it would break who uses them
- [x] The log, for who reads it after (ADR 0076)
  - [x] The frame and the step on every line, to match it with commands and screenshots
  - [x] The last 5 runs kept instead of overwritten: a player who starts the game again after a
        crash no longer loses its log; two copies at once have a file each
- [x] Files written on another thread: a write may take over 100 ms (ADR 0046), and Seedling saves
      while it is played (ADR 0077)
  - [x] Asked for by a field of the write, the JSON files' too; all written before the run ends
  - [x] A thread that sleeps until there is a file: semaphores, inside the engine
  - [x] Blink and Orbit save this way

**The garden**
- [x] Walking in the garden: the character animated, stopped by what is solid, followed by the camera
  - [x] The game's first layers, its icon, its package, its replay session: they grow with it
  - [x] Collisions in the rules, against their own grid of solid cells (ADR seedling-0001)
  - [x] A camera that follows: damping that does not depend on the frame rate and the world's bounds,
        in the engine; how they combine is the game's (ADR 0078)
- [x] The game's numbers read from a JSON file at the start, `tuning.json`: tuned without compiling
      again (ADR seedling-0001)
- [x] Growing: tiles hoed, planted, watered, harvested; plants that grow, thirst and die; the well,
      the wild seeds
  - [x] How the garden's cells are kept, so that it can later grow by blocks of land: decided before
        the save writes them (ADR seedling-0001)
  - [x] Their numbers in `tuning.json`, from a table that describes each one (name, place in the
        struct, limits): one description to read, check and later edit them
  - [x] A JSON Schema of the file: the text editor suggests the keys, explains them and marks the
        mistakes
  - [x] The file read again by a command, the garden left as it is

**Interface**, for screens more complex than a column of buttons; what asks for it is
Seedling's shop and a settings page in each game
- [x] Layout (ADR 0079)
  - [x] Anchors at every corner and side of the window
  - [x] Rows, columns and grids, cut from a rectangle; Blink's and Orbit's menus and Blink's shop
        moved to it
  - [x] How much of a text fits a width, cut at a character
- [x] Sliders and check boxes: the behavior in the engine, the look in each game (ADR 0080)
  - [x] A function to add each kind of widget, which asks for what it cannot do without
        (ADR 0081)
- [x] Moving among widgets with the keyboard, and changing a slider's value (ADR 0082)
  - [x] One widget with the focus, of the mouse or of the keys, whichever was used last
  - [x] Blink's and Orbit's menus and pause; the sandbox's two halls, entered with Enter
- [x] Seedling's action menu: what can be done to the cell in front, with the seeds carried. Space does
      what the cell asks for, and opens the menu only to choose among several (ADR seedling-0001)
  - [x] A screen that opens on a widget of the game's choice: the last one chosen (ADR 0083)
- [x] Panels and buttons from images: nine-slice, a painted frame cut in nine, its corners at their
      size, sides and middle stretched (ADR 0084)
- [x] Settings that stay: where their file is and what it holds, apart from the progress (ADR 0085)
  - [x] Blink and Orbit keep them in `settings.json`, beside the save
- [x] The settings page in Blink and Orbit: volume, vsync, the camera's shake, from the title and from
      the pause
  - [x] Blink's menu higher and tighter, Orbit's buttons less tall and closer: room for
        one more
- [x] Reborn's own look, from its sprite sheet for interfaces, in the sandbox: its two halls of
      widgets, its overlay. With the first of the engine's tools it moves into the engine (see
      v0.6.0)
- [x] Fullscreen: a window as large as its monitor, in Blink's and Orbit's settings pages and by F11
      (ADR 0086)

**The garden again**, once the interface is there: how it is worked is fine, how it is told is not
- [x] The map, looked at again before the save writes its cells (ADR seedling-0001)
  - [x] Larger, 64x48: the meadow, the well and the stall along the north, the player's land below,
        free to grow on the other sides
  - [x] Three lots for sale beside the land, as large as it, one with a pond: seen over their fence,
        closed until they are bought
  - [x] `seedling.garden` by an area: the land all planted, 192 cells, is too long for one reply
- [x] Work that takes time, every job its own: done at the end, a new direction interrupts it; a bar
      shows how far it is until the animations do
  - [x] Space held does the same work at the next cells: a row without a press at each
- [x] Obstacles, on the player's land and in the lots: weeds by hand, trees, stones, large trunks,
      boulders, brambles, each with its tool. The tools come from a command until the shop sells
      them (ADR seedling-0001)
  - [x] What is missing for an action told to the player: the tool, water, seeds
- [x] Art of our own, in a style of our own, in place of Kenney's: warm colors, an outline in each
      thing's own shade (ADR seedling-0001). More crops are drawn when they come
  - [x] Its sources as text and code, the map too; a script writes the images and the pictures' names
  - [x] A farmer, trees and buildings taller than a cell, drawn by rows, the nearer over the farther
  - [x] The props and the interface's pieces in atlases, each as large as it is drawn
- [x] The player's land told apart from the meadow, and why nothing can be done where the cell is not
      one for it: grass that is not the player's, a lot for sale, a can already full
- [x] Animations, moved by the game's steps: they stop when its time does
  - [x] The farmer working: the tool raised and struck, the can poured, what is hit shaken
  - [x] The plants that are well sway, those that need water stand still
  - [x] The pond's water, from Tiled's animated tiles

**An interface of its own**, before the shop, the first to use it
- [x] A font from an image of the game's, in the engine (ADR 0087); Seedling's letters, drawn first as
      the sizes of all the rest come from theirs
- [x] Seedling's sheet for its interface, drawn with its art and in the same style: panels, buttons
      in their states, slots for seeds and harvest, coins, a price sign, the bar of a job (ADR
      seedling-0001). What the menu, the corner, the bubble and the bar use is seen already, the rest
      with the shop
- [x] Text wrapped to a width, in the engine: the descriptions of what is for sale (ADR 0088)
- [x] A panel that scrolls, in the engine, by the wheel, the keys and a bar, the way its contents are
      larger: seeds and tools, when they do not fit a page (ADR 0090)
  - [x] Draws cut to a rectangle (ADR 0089)

**The shop and the growth**
- [x] How other simulators pace money and rewards, looked into before the prices and the shop
- [x] The garden's state always on screen: money, seeds, harvest, water
- [x] The stall, where customers come on foot (ADR seedling-0001)
  - [x] Looked into before the code: how often they come and what they pick, how much the shelves
        hold, what happens when they are empty, who sets the price
  - [x] The rules: the harvest on the shelves, sold a piece at a time to who wants that kind
  - [x] The customers seen: they come along the path, stop, pay and go, and show what they wanted
  - [x] Opened and closed by the player, by itself when all is sold; few pass by a closed one
  - [x] The closed stall drawn, and what is on its shelves; what who finds it closed says, in words:
        that it will come another time
  - [x] Its page: the places on the shelves, filled piece by piece or all at once, and the button that
        opens
  - [x] A plant gives more than a piece, a customer buys some, more at a larger stall
- [x] The shop, a building of its own beside the stall
  - [x] Its wares by category, a tab each: they can grow in number and the page stays short
  - [x] Seeds bought, the tulip and the pumpkin unlocked first
  - [x] A larger stall, twice: more shelves, more customers
  - [x] Tools: the axe, the pickaxe, the scythe
  - [x] Better tools: two cans, each larger and watering more cells at once, an axe and a pickaxe for
        what the first ones cannot clear, faster on the rest
- [x] The menu of the seeds and the bar at the bottom: only what the farmer has
- [x] Signs on the stall, on the shop and along the path
- [x] A hoe that works several cells at once: not missed, as the economy played in a test shows
- [x] More wells, built by the player: they fill the can, and feed the sprinklers around them
- [x] The lots sold: the price on a sign, the fence gone, each dearer than the last bought
- [x] The reasons of a refusal under a name of their own: some are not lacks (land not the player's, a
      full can)
- [x] The interface out of the view's file, the longest of the three games'
- [x] Sprinklers: the cells around each, with water near
  - [x] Built in hoed soil from the menu, as a seed is planted, and taken back for nothing
- [x] Prices and times tuned, with a whole economy played in a test
  - [x] A reason to buy the lots: larger stalls sell more, and the first land runs out

**Two languages**, English and Italian, before the scene and the hints bring more texts (ADR 0091)
- [x] Letters with accents, in a font from an image: a field that lists its characters (ADR 0092);
      Seedling's drawn
- [x] What Seedling shows apart from the names its commands and widgets use
- [x] The module, `modules/localization/`: texts by key, a JSON file for each language, values by name,
      plurals; a hall of the sandbox
- [x] Seedling's texts in both, tests that compare them and measure whether each fits its place
- [x] The system's languages, asked of the engine (ADR 0093); the choice on Seedling's settings page

**The rest of the game**, in this order
- [x] Save, title and pause
  - [x] The garden saved by itself, a copy for when the file is damaged; read with other numbers, a
        plant is as far as it was
  - [x] A title over the player's own garden, alive; a new garden asked twice; the pause
  - [x] Three gardens, each in its slot: one can be begun without losing another
- [x] Settings, from the title and the pause: the language, the system's until one is chosen; the full
      screen
- [x] A save that failed (a full disk) told to the player, not only to the log: the outcome of a file
      written in the background (ADR 0094)
- [x] The beginning, a short animated scene when a new game starts: a stall shut for years, that
      people still slow down for, and the farmer who opens it again. Skipped with Space, its text
      read again from the pause
  - [x] Its steps one after the other or together, each with how long it lasts and what it waits for:
        in the game, a candidate for the engine when a second game wants it (Hollow)
- [x] Hints that say what to do and not only what is missing, the farmer talking to itself in a box at
      the top (the can is empty, it is filled at the well): the first two times for each reason, and
      for what is new (the keys, the first thirsty plant, the first harvest to sell)
- [x] What playing it showed to be awkward, before the sounds, which follow what is seen
  - [x] The cell to work chosen without walking back and forth: a short press turns on the spot
  - [x] The stall not closed by mistake: after filling the keys go on to leave, and the button says
        what it closes
  - [x] A sale that is seen to be one: what was earned, on the customer and beside the money, and
        what the customer carries away
  - [x] The garden saved, told to the player: a sign in a corner, and in words in the pause
  - [x] The window left but still in sight, another program over a part of it: a check box in the
        settings, whether the game pauses, on at the start. Minimized it always does
  - [x] A row begun a cell too early: Space held takes the first work it comes to
  - [x] What a customer says, no longer covered by a hint: under its feet where there is no room above
- [x] README, icon, package, the replay session whole
- [x] Played by a few agents before the release: where one gets stuck, what is not understood
  - [x] A plant asked for from its first harvest, more often as more is gathered
  - [x] Watering only what is thirsty; the thirst told before the rest
  - [x] The first axe asked for before the better one; how to change the seeds to plant
  - [x] Corners walked round; the well, the stall and the shop worked from their corners
- [x] Weighed, and left to each game: which effect gives up its place when all are taken (Seedling has
      no such list), and the steps around a JSON file read or written. What is hard in them, a file
      missing or damaged, a write in the background, is the engine's already; to weigh again if
      another game repeats them

**A guide for the agent that makes a game from nothing**
- [x] Written while making this one: how a new game is created, in what order it is built, how each
      step is tried, which header has what. `games/README.md` says what a game is made of, for who
      already works in this repository
  - [x] Tried by an agent that made a small game with it, then corrected where it had stopped
- [x] A test that what the documents and the comments name is still in the code
- [x] An API reference generated from the headers, published by the CI (ADR 0095)
  - [x] The pages, made by `scripts/api-docs.sh` and by the CI
  - [x] Published on GitHub Pages at each push to `main`
  - [x] A link in the README
- [x] A game played at its own pace by who drives it, while somebody watches
  - [x] `wait` from a connection too, not only from a script (ADR 0097)
  - [x] Captures that do not stop the game, written by a thread (ADR 0098)
  - [x] The guide says when to play so and when a step at a time
- [x] A command for the window's size, `window.size` (ADR 0096): a narrow or small window was tried by
      hand

**The sounds, last of all**
- [x] Sounds, and music in the background, once all the rest of this version is there: the first game
      with music (see Audio in the backlog); their two volumes on the settings page
  - [x] Volumes by group, and fades made by the mixer (ADR 0099)
  - [x] Music compressed, QOA, decoded while it plays; `reborn-qoa` makes the files (ADR 0100)
  - [x] Seedling's effects, its two tracks and the birds, by others and CC0
  - [x] The two volumes, the music lower in the pause, silence when the window is left

## v0.4.0 — Solid foundations (released 2026-12-20)

**Continuous integration** (needed before the refactoring)
- [x] GitHub Actions, tests on every push (ADR 0054)
  - [x] The window and renderer tests in the Linux container
  - [x] Linux jobs on the container, its image kept in GitHub's cache
  - [x] Windows jobs, without the tests that need Vulkan
  - [x] The games' packages on every push; a tag drafts a release with them (ADR 0050)
- [x] A recorded session per game, and of the sandbox, its states, save and captures compared with a
      reference at each refactoring step: the same seed and input play the same game, so any difference is a
      regression (ADR 0055)

**Refactoring** (after Blink and Orbit, threading included)
In order: decisions first, then the large changes, the fine ones last, so no step undoes the one
before. Throughout: no new features; tests green after every commit, Linux checked; the games
behave as before, the sandbox too until its own step.
- [x] The rules, in ADRs and in `CLAUDE.md`, before any code changes: every later step applies one
  - [x] Comments and their format: the top of a file, public functions, inside the code (ADR 0056)
  - [x] Names: functions, types, constants, files (ADR 0057)
  - [x] Layout: where a file lives, public headers in folders, modules and backends (ADR 0058)
- [x] Defects found looking for duplicated code (four areas read in full, 2026-12-14). As for every
      candidate below, each is checked again when its turn comes: done, or dropped with the reason
  - [x] Windows: replacing a file failed at times with "Permission denied", another program holding
        it for a moment: a save could be lost
  - [x] Text cut in the middle of a UTF-8 character: a sound's name, a command's error, the error
        box's reason. The cut is one function, also where it was written by hand
  - [x] `reborn-cmd` on Windows sent accented letters in the system's encoding, not in UTF-8
  - [x] Captures: whether the window can be captured does not look at the format. Dropped: no GPU
        seen offers only formats the engine cannot read, and such a capture fails with its reason
  - [x] Tests that asked for vsync with `true`, which means off since it is an enum
  - [x] Orbit did not pause on the minimize event alone, Blink did
  - [x] Paused, Blink's effects went on, Orbit's held: now both hold
  - [x] CI: the key of the Windows tools' cache ignored the list of files kept in it
  - [x] The sandbox's replay took from 29 to 44 of its 50 seconds in `debug-asan`, and ran out of
        them once on a busy machine: the replays have a longer limit of their own
  - [x] Windows: a game's name with an accented letter stopped the build, the resource compiler did
        not read its file as UTF-8
- [x] Architecture: what to merge or split, and how, is chosen when we get there. Candidates so far
  - [x] What the Win32 and Xlib backends repeated (startup, shutdown, window slots) in common code
        (ADR 0059)
  - [x] The executable's name taken from its path in one place, for the files and the window's class
  - [x] A game declared once in CMake, its name written once (ADR 0060)
  - [x] What Blink's and Orbit's layers repeat, weighed one by one
    - [x] The window's size in pixels, from the app
    - [x] The HUD's text: Blink's over the UI's layout, as Orbit's. Its three small functions stay in
          each game on purpose
    - [x] The sounds (loading, playing, destroying a table of files): with the asset manager
    - [x] The icon's rasterizer: goes away with image decoding; before Seedling's icon
    - [x] The effects (a fixed number, aging and ending) and `save.json` around each one's document:
          to weigh again if Seedling has them, a third example shows the right shape
    - [x] Dropped: the trauma of the shake (two lines, the state is the game's by ADR 0043), the
          buttons with their actions, the glue, the look. Each game's own, free to differ
  - [x] One rule in two places, which must change together
    - [x] Written once: the swapchain's formats, the font table's size and index, the audio limits
          (stall, fade), a key's name in the commands, the error box's length, "a click may restart"
          and the legend's numbers in the games
    - [x] The versions of LLVM and of the Vulkan SDK, read by different programs: a test compares them
  - [x] Repeated in the engine, weighed one by one
    - [x] Written once: Vulkan's image barriers and views, adding a table of commands, the whole
          numbers among `command.c`'s arguments, the camera's corner, a rectangle's center
    - [x] The digits-only parser, with `reborn-cmd`'s: with the string library, below
    - [x] Dropped: "no allocator means the heap", a line with nothing to get wrong
  - [x] What goes into the engine: what is always true; a workaround in a game is the sign of a
        missing feature (ADR 0061)
  - [x] The public functions read again with that rule (ADR 0062)
    - [x] The camera's shake back to the games, one way of shaking among many: Blink's and Orbit's
    - [x] One way to draw a texture, `rb_renderer_draw_sprite`
    - [x] A button acts when the mouse comes up over it, as in every program
  - [x] The games and the sandbox read for workarounds, each noted in the backlog with the feature it
        asks for
  - [x] The features that remove the most of them at little cost, each with its choices first
    - [x] Rounded corners and a border, fields of a sprite (ADR 0063)
    - [x] Lists in a command's reply, written with the JSON writer itself (ADR 0064)
    - [x] Blending between two directions the shorter way, `rb_angle_lerp`. Turning toward one at a
          steady speed, which Orbit and the vectors hall both do, stays theirs: one way among many
  - [x] Repeated in the tests: opening a window with its renderer, the platform's fixtures,
        comparing floats; in the sandbox, the tables' styles. The platform's own tests still open
        their windows by hand: that is what they test
  - [x] Swappable backends: the renderer's behind a table of functions, as audio's, chosen at startup
        (ADR 0065). The platform's stays chosen when building (ADR 0059)
  - [x] A null backend for the renderer, as audio has. Not for the platform, which has no user for
        one yet: in the backlog, with rendering without a window
  - [x] The platform hands out native window handles, the Vulkan backend creates the surface
        (ADR 0059)
  - [x] Subsystem startup in the app: a flat sequence, one shutdown for every case
  - [x] With `REBORN_SHARED` `reborn-cmd` and the tests did not link. Dropped with the option, which
        nobody used: back, if chosen, with hot reload (ADR 0066)
  - [x] Where the stateless OS services go, apart from the window system: `core/os/` (ADR 0059);
        the move is with the layout, below
- [x] Layout, by its rules (ADR 0058): moves only, in commits of their own (`git mv` and the
      `#include` lines, so git follows each file's history)
  - [x] Math, memory, containers, files, JSON, compression and the UTF-8 decoder under `core/`
  - [x] The system's services, the clock included, under `core/os/` (ADR 0059), their header split
        as their sources are (console, memory, libraries, files)
  - [x] The audio backends under `audio/`
  - [x] Public headers into their subsystems' folders, their guards after the path
- [x] Names, by their rules (ADR 0057): a public rename reaches every caller, so one global pass
  - [x] The list of renames, old and new, reviewed before touching the code
  - [x] With it, a rule for `2d` and `3d` in a name: only where the same name would mean two
        things (`rb_camera2d`), not where the type tells (`rb_vec2`) or both share it
        (`rb_angle_lerp`)
  - [x] The renames: engine, games, sandbox and tests together
- [x] Comments, by their rules, last: they describe the final names and shapes
  - [x] The SPDX lines in every C file and shader, by a script, in a commit of their own
  - [x] Every public header and function documented (the contract first), no ADR cited
    - [x] `core`
    - [x] `image`, `platform`
    - [x] `renderer`, `audio`
    - [x] `text`, `command`, `ui`, `app`
  - [x] Inside the code (`.c`, games, sandbox, tests, CMake): comments that restate it dropped, the
        rest brought to the rules; no ADR cited, the reason in words
    - [x] `core`
    - [x] `image`, `platform`
    - [x] `renderer`, `audio`
    - [x] `text`, `command`, `ui`, `app`
    - [x] The games and the sandbox
    - [x] `tools/`, CMake, the scripts, the containers, the CI
    - [x] The tests, the recorded sessions too
  - [x] The two TODOs in the code, both written before threads: the CRC table is a constant, no
        longer built on the first call; `strerror` was safe already, a buffer per thread on both
        systems
  - [x] Comments found wrong: `clear_pause` and `blink_step` in `blink_rules.h`, a new effect's
        place in `blink_view.h`, the pause bars in `orbit_view.c`
  - [x] Code found wrong while documenting it, each fixed after the comments, with a test
    - [x] The null audio backend at the shortest latency (10 ms): its buffer is one block long, so
          every write counts as an underrun and logs a warning
    - [x] `rb_camera2d_fit` with `whole_pixels`: exact on one axis only, the design area's size
          already rounded (16x9 in 1366x768: 85 x 85.02 pixels a unit)
    - [x] A border half the shorter side wide leaves a middle line of `color` one pixel wide
    - [x] `rb_renderer_startup` is public, but only the application layer can begin a frame
    - [x] `rb_command_arg_f32` refuses a number too small for an f32 (1e-50) saying it "is not a
          finite number"
    - [x] Started with a double click on Windows, a game whose `configure` fails ends without a word:
          the error box covers only what fails once the logger has started
    - [x] A real press of a mouse button an agent holds down does not take it over, as a key's
          does and the input page says of both
    - [x] `render` can receive an alpha of 1 or more, promised below 1: paused from the first frame,
          and in the frame a quit leaves with steps still due
    - [x] The command server refuses a line of 1023 bytes, the most allowed, when it ends in `\r\n`
    - [x] PulseAudio: a server alive but no longer playing held the audio thread in its write,
          and the shutdown with it: a game never ended (ADR 0067)
    - [x] Xlib: a check for a window id that Xlib never returns
    - [x] Vulkan: a lost surface and the swapchain's other errors are logged as `VK_UNKNOWN_RESULT`
    - [x] Vulkan: when the wait for a capture or a texture's upload fails, what the GPU may still be
          using is destroyed
  - [x] `-Wdocumentation` among the warnings: tags that do not match the signature
  - [x] A check for what Clang does not see, a script run by CTest, each rule added when the code
        follows it
    - [x] A file with no SPDX lines, an `#include` of a layer above (ADR 0058)
    - [x] An `RB_API` declaration with no comment, with the public headers
    - [x] An ADR cited, a TODO, with the comments inside the code
    - [x] Dropped: a name against the rules (ADR 0057), which takes judgment, not a pattern
- [x] The ADRs reorganized: one changed in part says so in its header; the index by subject
  - [x] Dropped: merging them (their numbers are in the changelog and in the commits), shortening
        the long ones, today's names and paths in the old ones: *Accepted* stays immutable
- [x] The sandbox, changed on purpose: only what is worth seeing or hearing
  - [x] Five halls with only text to show removed, similar ones merged: from 20 to 12
  - [x] A hall's keys work in that hall only
  - [x] Less text in the halls; the HUD scale off the overlay
- [x] Documentation
  - [x] READMEs and `CLAUDE.md`: each with one reader; the conventions in a page of their own
  - [x] For agents: the rules of the C code loaded with the first C file, hooks for formatting and
        for the sources' rules
  - [x] Feature pages: one form, the example first, then what a user sees, then how it is made;
        the decisions left to the ADRs, the future to this file; the Vulkan backend on its own
- [x] A draw outside `render` always stops on an assert: one in `update` passed, as with input read
      late the frame has already begun
- [x] Strings (ADR 0068)
  - [x] First, how fast today's code is (comparing, reading numbers, composing): what to compare
        the new one with
  - [x] `rb_string`, a view of a text, with the functions that have a user today
  - [x] The engine's functions and structs take and return it, from `core` up, with their callers
  - [x] The whole numbers read from digits, written three times, and the executable's name on it
  - [x] Blink, Orbit and the sandbox compose the texts they draw in the frame arena
- [x] The architecture in SVG diagrams, from the top down: the engine between game and system, its
      layers and what each is responsible for, a frame of the loop with who takes part and on which
      thread; from there to the feature pages
- [x] The repository's description and topics on GitHub

## v0.3.3 — Orbit, livelier (released 2026-12-13)

**Orbit**, livelier (ADR orbit-0002)
- [x] Stars inside the ring to hit with the ball; five complete a level
- [x] Levels: a faster ball, a ring that shrinks faster, a narrower arc, bumpers from the third
- [x] A combo: stars and bounces on the arc's middle; x2 from 4, x3 from 8
- [x] Power-ups: a wider arc, slower balls, a shield, three balls
- [x] The title's menu, the legend, the credits, a pause on screen, MENU at game over
- [x] Its best score saved, with a save layer of its own, shaped like Blink's
- [x] Trails, rising points, the camera's shake, eight sounds

**Engine** (from Orbit's needs)
- [x] The buttons' behavior (ADR 0052): layout, hover, press, disabled; each game its look; Blink
      migrated; the sandbox's hall
  - [x] `rb_rect_contains`

## v0.3.2 — A game to take home (released 2026-12-13)

**Progress that stays**: Blink remembers between sessions, and the points buy something.
- [x] Engine: save data (from the backlog's file system items)
  - [x] Where and how (ADR 0046): the player's folder (`%APPDATA%`, `~/.local/share`) under
        `reborn/<game>/`, created by the first write; every write forced to the disk, so a power
        cut leaves the old file or the new one; `--save-dir` for tests and agents; a missing save
        read as nothing; the sandbox's saves hall
  - [x] The format (ADR 0047): JSON, a reader into a tree and one writer, the command replies'
        too; a version in each saved document; the sandbox's JSON hall, the saves hall in JSON
- [x] Blink: the best score saved (ADR blink-0005): `save.json`, a save layer, NEW BEST; the
      engine's `rb_json_read_file` and `rb_json_write_file`
- [x] Blink: coins and a shop (ADR blink-0006): a coin every 10 points; room for a 4th and a 5th
      life (3 at most without it), the hourglass; items switched on or off; the best score still one

**A game to take home**: a player without development tools downloads Blink and plays it (its ADR).
- [x] A portable package per platform, built by CMake (`install()` rules, CPack): a zip on Windows,
      a `.tar.gz` on Linux, with the executable, its assets, a README and the credits
  - [x] One archive per game (ADR 0050): `reborn_add_game_package`, `cpack --preset release`; a
        `README.txt` for the player; Blink and Orbit
  - [x] Release builds carry Microsoft's C runtime (static runtime): no Visual C++ Redistributable
        to install
  - [x] Linux packages built on Ubuntu 22.04 (glibc 2.35), in a container of their own
  - [x] The application icon (ADR 0050): icon and version in the executable on Windows, the sandbox
        too; on Linux `add-to-menu.sh` in the archive, `WM_CLASS` on every window
- [x] A game started with a double click (ADR 0050): the log in the player's folder, beside the
      saves; no console window on Windows (release builds); an error box when it cannot start
- [x] Setup scripts for who builds from source (ADR 0051): `scripts/setup.ps1` (winget),
      `scripts/setup.sh` (Ubuntu, Debian), which the tests' container runs too

## v0.3.1 — Livelier games (released 2026-12-07)

**Livelier games**: Blink and Orbit, more dynamic, and fair as they get harder.

**Blink** (ADR blink-0002): today players lose before 20 points, to luck (from the 18th hit a far
square cannot be reached) more than to skill
- [x] A fair curve: a square's time from Fitts's law (the distance from the last click over its
      side), times a margin that shrinks with the score; each hit's time logged to check it
- [x] Levels: every 10 hits, LEVEL N over an empty field
- [x] Several targets at once: the chain's square plus bonuses with their own timers; one target per
      click, the topmost
  - [x] Gold (3 points), heart (a life, up to 5), bomb (what lies within its radius is hit, bombs
        in a chain), trap (a click costs a life), clear (rare: every target is hit)
  - [x] Bonuses drawn by weight after a hit; a bomb with 3 small squares around it; from level 3 a
        swarm of 5, one time in three around a bomb
  - [x] Specials drawn better: a glow, a bomb's fuse, a beating heart, a throbbing trap, a
        spinning star whose wave covers the field
  - [x] Each kind common from its level, rare before it (a surprise); a trap never before
  - [x] After a clear, a second of empty field before the next square (its wave, the shake)
- [x] Combos: ×2 from 5 hits, ×3 from 10; a click outside, a lost square or a trap resets
- [x] Feedback
  - [x] The bomb's and the clear's waves, the level banner, the multiplier in the HUD
  - [x] Points rising from each hit; the new multiplier rising from the hit that raised it
  - [x] The screen shaking: a bomb, a clear, a life lost (the engine's camera, below)
- [x] Sounds: gold, heart, bomb, clear, trap, a level, a multiplier (CC0), a bonus's in place of
      the hit's
- [x] The title screen: the name and buttons, PLAY, LEGEND (every kind, its look and what it
      does), CREDITS (the sounds' authors, the font, the engine); Space, L, C (ADR blink-0003)
- [x] A pause: a button in a corner kept free of targets, Esc, the window losing its focus;
      the field hidden, READY on resume (ADR blink-0003)
- [x] More to click (ADR blink-0004): a wave of solid squares in place of the next one, one life for
      the whole wave; a swarm frame left to vanish resets the combo; a bomb with nothing of its
      own, landing where it catches the most
- [x] `blink.state`: every target, the level, the combo; README, tests
- [x] `blink.restart <seed> [level]`: games that begin at a later level, to try its kinds

**Engine** (from Blink's needs, each with its ADR and a sandbox hall)
- [x] A draw by weight from the random generator (which bonus appears; ADR 0042)
- [x] The camera's shake (ADR 0043): a trauma that drains, smooth noise, a pure function

## v0.3.0 — Second game (released 2026-12-06)

**Orbit** (2D): a ball bounces inside a ring; rotate an arc along the ring to keep it in, while the
ring shrinks.
In order, like Blink: the game starts as soon as it can run, without sound, so later steps answer
its real needs; each new engine piece is shown in the sandbox too. Its collisions (the ball against
the ring and the arc, the arc a shape of its own) and its phases (title, playing, paused, game
over) stay in its rules.
- [x] 2D math for angles and bounces (ADR 0026): dot product, length, normalization, reflection, a
      vector from an angle and rotated by one
- [x] Sprites (ADR 0027): one general draw (`rb_sprite`: rectangle, rotation, texture, region,
      color), turned about its center by the CPU as a corner and two edges, in ADR 0026's
      convention; the earlier draws are its shorthands
- [x] Circles (ADR 0029): discs, rings, arcs and sectors in one struct (`rb_circle`), computed per
      pixel from a signed distance in a pipeline of their own, edges fading over one pixel; flat
      arc ends
- [x] Orbit, playable without sound (ADR orbit-0001): held input as one snapshot per step, contacts
      at their exact time within the step, motion drawn between two copies of the state
  - [x] Layers (rules, input, view, glue), rules, input and view tested
  - [x] The ball bouncing off the arc, its new angle set by where it hits; the ring shrinking;
        score, speed-up, lives, game over, restart
  - [x] The arc turned by keys and by the mouse, which aims it at the keys' speed
  - [x] Moves drawn between steps with `alpha` (ADR 0011): the first game whose objects move
  - [x] Pause: a key, and on focus loss
  - [x] Title screen, HUD and game over in text; the window icon drawn in code
  - [x] Seed, score and events logged; `orbit.state` and `orbit.restart <seed>`
  - [x] Played by an agent on Windows and under Xvfb
  - [x] Its README, listed in the games
- [x] What Blink and Orbit both compute, in the engine; the copies migrate to it (ADR 0031)
  - [x] HUD scale helper (ADR 0021, G1): the whole scale per N pixels of window height that keeps
        bitmap text sharp, N the game's
  - [x] `rb_clamp` in `reborn/math.h` (GLSL's `clamp`), for the copies in Orbit's rules, the
        sandbox and the icons; the mixer's volumes and samples need it next. NaN passes; the colors
        keep their own NaN guard. `f32` only: the swapchain's `u32` one stays until a second
        integer user
- [x] Files and the game's assets (ADR 0032)
  - [x] A game's assets in `games/<name>/assets/`, copied by the build next to the executable
        (`reborn_add_assets`, `bin/assets/<name>/`)
  - [x] Read and write whole files (`reborn/file.h`): reads from an allocator, writes through a
        temporary file moved over the old one
  - [x] Asset paths resolved from the executable's folder (`RB_FILE_ROOT_ASSETS`); the user's paths
        stay relative to the current directory
  - [x] Paths in UTF-8 on Windows, converted to UTF-16 in the platform layer, `argv` included;
        the log, `--script` and `screen.capture` moved to it
  - [x] The sandbox's files panel: the folders, a text asset with a non-ASCII name, F reads it again
- [x] Threading, as much as the audio thread needs (ADR 0033)
  - [x] Named threads, our own wrapper over the OS
  - [x] Atomics (C11), and a lock-free single-producer single-consumer ring
  - [x] Logging from other threads: a queue per thread, drained by the main thread
  - [x] The sandbox's threads overlay: a ticker timing its log calls, a race between threads
- [x] The sandbox as a gallery (ADR 0034): every feature a hall in the world, instead of HUD
      panels that overlap
  - [x] A camera in part of the window (engine): `rb_camera2d.viewport`, the Vulkan viewport the
        whole image, the field placed by the projection, the scissor clipped to the image
  - [x] Halls in rows by area: 1-9 fly to an area at a whole zoom (sharp bitmap text), the arrows
        between halls, 0 the overview, a click on a hall; WASD and the wheel (about the cursor)
  - [x] A flight of 0.4 s, eased, the zoom in logarithms, on the wall clock (works paused)
  - [x] `sandbox.goto <hall|area|all>` for agents, without a flight
  - [x] The overlay (L, off at start): stats, frame-time graph, HUD scale; the threads in a hall
  - [x] `sandbox/src/game.c` split into a file per hall, a table in `gallery.c`
  - [x] Checked on a Linux desktop (Xvfb, real keys and clicks)
- [x] Moving a 2D camera, out of the gallery (ADR 0035): `rb_camera2d_fit` (whole pixels a unit,
      a margin), `rb_camera2d_zoom_at`, `rb_camera2d_blend` (the zoom by a steady factor),
      `rb_smoothstep`; the gallery uses them. Following a target waits for Seedling
- [x] Audio (ADR 0036: the device first, then a group per step)
  - [x] A backend per platform on the audio thread, chosen from a table of functions: WASAPI on
        Windows, PulseAudio's simple API on Linux, opened at run time (approved)
  - [x] No device (Docker, CI): logged, the null backend plays at the device's pace; a device lost
        while playing hands over to it, the real ones retried every 2 s
  - [x] `audio.state` (device, buffer, writes, underruns, devices lost, peak); the test tone and a
        stall (`audio.tone`, `audio.stall`) until sounds exist; the sandbox's audio hall
  - [x] Mixer: sounds copied in memory, 32 voices summed (volume in dB per voice, loop, a stop
        that fades), a master that glides, the clamp counted; requests over the SPSC ring, a
        sound freed once the audio thread lets go of it; `audio.volume`, the voices in
        `audio.state`; the sandbox's mixer hall
  - [x] WAV files, our own decoder (PCM 8 to 32 bits, float, mono or stereo), loaded whole into a
        sound (`rb_sound_load`); rates converted to 48 kHz at load by a windowed sinc,
        polyphase; `audio.sounds`; the sandbox's WAV hall
  - [x] Where the WAV files come from: CC0 downloads (approved), credited in `CREDITS.md`
    - [x] The sandbox's: four from Freesound, one per sample format, in `sandbox/assets/sounds/`
    - [x] Orbit's: six from Freesound, chosen by listening, in
          `games/orbit/assets/sounds/`
  - [x] `audio.capture [path] [seconds]`: the last seconds played (a ring of 10 s the audio
        thread fills, copied on request), saved as a float WAV, so agents check what plays
- [x] Orbit's sounds (ADR 0036): a new game, the launch, a bounce, a miss, the game over, pause and
      resume
  - [x] A sound layer, `orbit_sound.c` (rules, input, view, sound, glue): the step's events choose
        the cues (pure, tested), each sound once a step; then loaded and played through the engine
  - [x] The files, credited in `games/orbit/assets/CREDITS.md`; their volumes evened out (by RMS)
  - [x] Checked by an agent with `audio.capture`; README and tests updated
- [x] Blink's sounds (ADR 0036): a new game, a hit, a click beside the square, a lost square, the
      game over (alone on the last square); `blink_sound.c` as Orbit's, five CC0 files

**Blink, more playable** (from playing it: a click on the square's edge misses, the square is tiny
by the time the mouse gets there, nothing answers a click)
- [x] Events that carry what happened and where, in order (ADR blink-0001), instead of the step's
      bits
- [x] Clicks outside the square logged at debug level with their distance from it: misses measured,
      not guessed
- [x] Feedback for every click and every lost square, drawn by the view and timed by the steps, so
      a replay shows it the same
- [x] A forgiving hit test: the click tested against the square as the player saw it, 50 ms earlier
      (latency compensation)
- [x] The timer apart from the target: the square stops shrinking at 40% of its side; the shortest
      lifetime 0.6 s (0.4 s was less than reaction plus the mouse's travel)
- [x] READY for 0.6 s before a game's first square
- [x] Input-to-screen latency (engine, ADR 0037): the input was read before the frame's waits and
      aged during them; now read after, on any hardware. Shortening the queue waits in the backlog
  - [x] The loop's order: commands, begin (the waits), steps, render, end
  - [x] The input's age when the frame is handed over, average and worst, in the frame statistics,
        `stats` and the overlay
  - [x] `rb_app_set_input_sampling` (late, early for comparison) and `input.sampling [late|early]`
  - [x] The sandbox's latency hall: a square on the mouse next to the system cursor, the input's
        age; I switches late and early
  - [x] Measured on a real display: 16.5 ms early, 0.3 ms late (release, 60 Hz)
- [x] Blink's latency grace (ADR blink-0001) after the engine's shorter latency: 50 ms to 35 ms
- [x] Tests, README and an agent's game updated

**Engine**
- [x] Command registry on a hash map (ADR 0022, F2; ADR 0038) instead of the linear scan of a
      fixed table
  - [x] Hash map, allocator-aware, public: `u64` keys to `u64` values, linear probing, removal by
        backward shift, doubled before three quarters; deterministic, lookups never write
  - [x] Name hashes: FNV-1a 64 over bytes and a length, no seed, frozen by its test vectors (they
        will be stored in files); later shared by asset IDs, string interning, console variables
  - [x] The registry moves to it; the table keeps the order for `help`
  - [x] The sandbox's hash map hall: a live map's slots, keys added and removed by hand
- [x] Vsync at run time (ADR 0039): with vsync on, frame times sit at the refresh period; off,
      fps, 1% and worst show what the engine can do (ADR 0025)
  - [x] `rb_vsync`, an enum of intents (on, off; adaptive with its first user) instead of a `bool`
  - [x] `rb_renderer_set_vsync`: the swapchain rebuilt with the new present mode at the next frame
  - [x] `renderer.vsync [on|off]` command
  - [x] The sandbox's vsync hall (Y); the overlay shows the present mode change
- [x] Threads readable by agents (ADR 0033, 0040): whether the audio thread lives, fills or drops
      its log queue, and what its log calls cost, without a screenshot
  - [x] A registry of the live threads in `core/thread.c` (a fixed table, filled by start, emptied
        by join), not the logger's list of queues: the logger is not the threads' registry
  - [x] The cost of log calls measured by the engine on every thread (last, average and worst in
        `rb_thread_stats`), not by the sandbox around its own calls: the audio thread's too, and
        the trigger of our own formatter becomes checkable; `running` until the function returns
  - [x] `thread.stats` command: id, name, running, log queue (queued, capacity, dropped), log call
        cost
  - [x] The sandbox's threads hall reads the engine's numbers and lists every thread alive; a
        `sandbox.state` (the current hall, the camera, every hall) with it

## v0.2.0 — First game (released 2026-11-27)

**Blink** (2D): a colored square appears at a random spot; click it before it vanishes. It speeds
up, a miss costs a life; score and lives are shown as text.
In order: each step needs the ones before, and each new engine piece is shown in the sandbox too.
The game starts as soon as it can run, so later steps answer its real needs instead of guesses.
No batching yet: a few hundred quads and glyphs fit one draw each.
- [x] 2D math and camera (ADR 0016)
  - [x] Vectors, rectangles, matrices, orthographic projection
  - [x] World units independent of the window's resolution, the design area always whole
        (letterbox), zoom
  - [x] Screen-to-world and world-to-screen conversion
  - [x] World and window pixels in the same frame (UI and debug drawing in pixels)
- [x] GPU memory and textures (ADR 0017)
  - [x] One device memory allocation per resource
  - [x] Uploads through a staging buffer
  - [x] Nearest and linear samplers, one descriptor set per texture
  - [x] Texture handles: create from RGBA pixels, destroy, validity, a cap on live textures
  - [x] Tinted textured quads; plain quads through a 1x1 white texture
- [x] Fonts (ADR 0018)
  - [x] The engine's own 8x8 bitmap font: ASCII, a box for the rest
  - [x] Glyph sources feeding a shelf packer into one atlas
  - [x] Glyph and font metrics
  - [x] Drawing a region of a texture
- [x] Random number generator (ADR 0019)
  - [x] PCG32 with an explicit seed, the same sequence everywhere, owned by the caller
  - [x] Integers in a range without modulo bias, floats
  - [x] The engine-wide rule for header-only code
- [x] Blink, the first game (ADR 0014). Assets deferred: Blink has none. From here on Blink drives
      the engine tasks
  - [x] Layers (rules, input, view, glue), rules and input tested
  - [x] Playable without text: the shrinking square, speed-up, lives, game over, restart
  - [x] Seed, score and lives logged
  - [x] Games in the build, one target each; one test runner for the engine and the games
  - [x] A README per game, a list of the games
- [x] Window icon (ADR 0020)
  - [x] One icon at several sizes, set before the window shows
  - [x] Sizes picked for the window's DPI (Win32), every size given (X11)
  - [x] An image type for RGBA pixels, later shared by the PNG writer and captures
  - [x] Icons drawn in code by Blink and the sandbox
- [x] Text rendering (ADR 0021)
  - [x] Drawing and measuring with a reusable style: size, color, alignment
  - [x] Anchors with horizontal and vertical alignment, several lines
  - [x] UTF-8 decoding, the missing glyph for unknown characters
  - [x] In window pixels or world units
  - [x] Layout apart from the drawing, tested without a GPU
  - [x] Blink's title screen, HUD and game over at a whole pixel scale

**Driving a game from an agent** (an LLM agent plays and checks Blink on its own, on every
platform and without clicking by hand; the sandbox exposes the same commands). In order.
- [x] Command system (ADR 0022)
  - [x] Named commands with arguments, one JSON line per reply
  - [x] Registered by the engine and by each game
  - [x] Scripts run at startup
  - [x] A local TCP server, polled without a thread; sockets in the platform layer
  - [x] The engine's command-line options
  - [x] Run control: pause, resume, step, wait, quit; status and help
  - [x] A command-line client
  - [x] Blink's state and a restart with a seed
- [x] Input injection (ADR 0023)
  - [x] Keys, buttons, mouse and wheel queued for the next step, seen as real input
  - [x] The same on every platform, without a display
  - [x] Injected input kept through focus loss
  - [x] Real input turned off, input state shown
  - [x] Keys and buttons by name
  - [x] Engine commands grouped by subsystem
  - [x] Blink played by an agent on Windows and under Xvfb
- [x] Screen capture (ADR 0024)
  - [x] A frame captured on command and saved as PNG
  - [x] Swapchain readback
  - [x] Own PNG writer
  - [x] Reusable layers: checksums (CRC-32, Adler-32), DEFLATE, zlib
  - [x] A test-only inflate; captured pixels checked by tests
  - [x] Blink seen by an agent on Windows and under Xvfb

**Tests**
- [x] Tests in parallel by default, none sharing a file or a port with another
- [x] `app_run.frame_arena_is_reset_every_frame` no longer fails under load (once in six runs of
      the window tests): one slow frame (the first one, hundreds of ms) held the time of all
      50 updates, and the loop quit before a second render. The test now ends after 5 renders
- [x] `clock.short_sleep_is_far_below_a_frame` no longer fails under load (once in about ten full
      runs): with every core busy, 1 ms sleeps last 8 to 145 ms for seconds in a row, and all five
      tries could land there. The tries now stop at the first short sleep, or after 10 s

**Sandbox stats overlay** (the sandbox shows a frame-time graph built from quads, toggled with L;
these steps put numbers next to it, now that text can be drawn).
- [x] Numbers in the overlay (ADR 0025)
  - [x] Frames per second; average, 99th percentile and worst frame time
  - [x] Work, update and render time: the frame without its waits, measured by the engine
  - [x] Steps per second
  - [x] Memory per tag, the arenas with their committed pages, the process from the OS
  - [x] Validation counts
  - [x] GPU, present mode, vsync and swapchain size
  - [x] The same numbers as commands: `stats`, `memory.stats`, `renderer.info`
- [x] Decide whether the overlay stays in the sandbox or becomes an engine feature any game can
      toggle: the engine measures and publishes, the sandbox draws (ADR 0025, A3); an engine
      overlay comes with the debug UI or the first game that asks

## v0.1.0 — Foundations (released 2026-11-23)

- [x] Project setup (ADR 0001, 0002, 0003, 0005)
  - [x] Folder layout, git
  - [x] CMake with presets: Clang, Ninja, C17
  - [x] Static engine library
  - [x] Single-source version
  - [x] Docs: changelog, roadmap, ADRs, feature pages, notes for agents
  - [x] Every preset built on Windows and on Linux (Docker)
- [x] Unit testing (ADR 0004)
  - [x] Own framework: test macros, expectations, auto-registration
  - [x] CTest integration: one entry per test, JUnit output
  - [x] Tests mirroring the engine's folders
- [x] Platform layer and windows (ADR 0006, 0007)
  - [x] Platform abstraction; Win32 and Xlib backends
  - [x] Generational handle pool and index-only ring buffer
  - [x] Event queue
  - [x] Window lifecycle: resize, focus, minimize, move
  - [x] Keyboard and mouse by physical key position
  - [x] Linux scripts gate on the tests; the sandbox runs on a Linux desktop
- [x] Logging (ADR 0008), before the windows were finished, to see their events
  - [x] Levels, colored console, file
  - [x] Asserts
  - [x] Structured output (JSON lines) for LLMs
- [x] Game lifecycle (ADR 0009, 0011)
  - [x] Monotonic clock and sleep, also behind the logger's timestamps
  - [x] Application interface: configure, init, events, update, render, shutdown
  - [x] The game's state allocated by the engine
  - [x] Game loop: frame timing, per-frame arena, optional frame cap
  - [x] Fixed timestep with an accumulator, one pump per step
- [x] Memory (ADR 0010, 0012)
  - [x] Virtual memory: reserve, commit, decommit, release
  - [x] Arena over virtual memory or a caller's buffer, temp scopes
  - [x] Allocator interface, arena adapter, heap allocator; systems start from an allocator
  - [x] ASan poisoning inside arenas
  - [x] Failing allocator for tests
  - [x] Allocation tracking by tag, leak report, arena high-water mark
- [x] Vulkan renderer (ADR 0013, 0015)
  - [x] Vulkan loaded at run time
  - [x] Vulkan 1.3 instance, validation layers, debug messenger
  - [x] Surface, GPU choice (a CPU implementation as last resort), device, swapchain rebuilt on
        resize
  - [x] Command buffers, synchronization, two frames in flight
  - [x] Linear colors, the clear color set by the game
  - [x] Shaders compiled at build time and embedded, a quad pipeline
