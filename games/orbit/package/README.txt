ORBIT
=====

A ball bounces inside a ring. Turn the arc along the ring to keep it
in: where the ball hits the arc decides where it goes next. Every
bounce is a point and makes the ball faster; the ring keeps shrinking.
A ball that gets past the arc costs a life.


START
-----

Windows: double-click orbit.exe.
Linux:   from a terminal, in this folder: ./orbit
         To have it in the applications menu: ./add-to-menu.sh
         (again if you move the folder; --remove takes it away)

Nothing to install: the game runs from this folder, wherever it is.


CONTROLS
--------

Left/Right arrows, A/D   turn the arc
Mouse                    the arc turns toward it
Space, Enter, click      play; a new game after the game over
P, Esc                   pause and resume

The game pauses by itself when its window loses the focus.


REQUIREMENTS
------------

A graphics card whose driver supports Vulkan 1.3 (most cards from 2016
on, with an up-to-date driver).

Windows: Windows 10 or 11, 64-bit.
Linux:   x86-64 with glibc 2.35 or newer (Ubuntu 22.04, Debian 12,
         Fedora 36 or later); X11, or Wayland with XWayland; PulseAudio
         or PipeWire for the sounds (without them the game is silent).

If the game does not start, its log says why, orbit.log.jsonl:

Windows: %APPDATA%\reborn\orbit\logs\
Linux:   ~/.local/share/reborn/orbit/logs/


CREDITS AND LICENSE
-------------------

Made with Reborn Engine. The sounds are CC0, from Freesound: their
authors are listed in CREDITS.md. The game is under the MIT license:
LICENSE.
