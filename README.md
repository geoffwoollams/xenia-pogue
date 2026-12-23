<p align="center"><img src=".github/xenia-pogue.svg" width="128" alt=""></p>

<h1 align="center">xenia-pogue</h1>

<p align="center"><i>Xbox 360 games, no emulator in sight.</i></p>

Runs Xbox 360 games for [Pogue](https://github.com/geoffwoollams/pogue). It is
[xenia-edge](https://github.com/has207/xenia-edge) without its interface: no menus, launcher or settings window. The game
opens in a window of its own, with its own name, and the program ends when the game does.

It has the same title bar and in-game menu as Pogue's other runners. View+B on a controller, Shift+Esc or the title bar's
menu button opens the menu: pause, volume, screenshot and quit. In full screen the title bar slides down when the mouse
reaches the top.

It is one program of about 28 MB (8 MB to download) for 64-bit Linux (glibc 2.35 or later), and needs a graphics card with Vulkan.
There is one for x86_64 and one for ARM64. The ARM64 one has only been tried under emulation so far, not on an ARM computer.

[DESIGN.md](DESIGN.md) explains how it all works and why.

## Using it

```
xenia-pogue info PATH [--icons FOLDER]   # the games at PATH: names, ids, discs, icons (JSON), without starting them
xenia-pogue patches TITLE_ID HASH        # the patches for that build of a game (JSON)
xenia-pogue controllers                  # the controllers plugged in (JSON)
xenia-pogue launch PATH                  # shows the game, returns when it ends
    --title NAME         the window's title
    --disc PATH          a disc of the game's set, in order; once for each
    --patch NAME         turns a patch on; once for each
    --player DEVICE=N    gives a controller's id, or keyboard, to player N; the rest are player 1's
    --windowed           starts in a window rather than full screen
    --set NAME=VALUE     one of xenia's own settings
```

`PATH` is a disc image (`.iso`, `.zar`), a folder with a `default.xex` in it, a Games on Demand or Xbox Live Arcade
package. `info` also takes a folder with any of those somewhere inside, and gives each game's own `path` for `launch`. F11 or Alt+Enter goes in and out of full screen.

The launcher gives the title bar and the menu the game's picture, a logo, a colour and a language with pogue-overlay's
`POGUE_OVERLAY_*` variables.

Saves, profiles, shader caches and `log.txt` live in `~/.local/share/xenia-pogue/`, or in the folder `XENIA_POGUE_DATA`
names. Game patches are read from `patches/` there.

## How Pogue uses it

Pogue downloads what [`downloads_xenia.txt`](downloads_xenia.txt) lists: this program, and the
[game patches](https://github.com/xenia-canary/game-patches) from their authors' own repository. The file has the same
format as wine-pogue's `downloads.txt`.

When a disc image or a game folder is dropped on Pogue, `info` says what it is and `patches` what can be changed in it.
To play, Pogue runs `launch` and waits for it to return.

## Licences

xenia-pogue's own work is under the GPL 3.0 or later ([COPYING](COPYING)), and so is the program as a whole. Xenia and
xenia-edge, which it is made from, stay under BSD 3-Clause ([LICENSE](LICENSE)).

One term is added under section 7(b) of the GPL 3: the attribution **"Based on xenia-pogue by Geoff Woollams,
https://github.com/geoffwoollams/xenia-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where.

A release has the licences of the
libraries in it in `THIRD-PARTY`, and the source of those under the LGPL (FFmpeg, mspack and pogue-overlay) beside it.
[`upstream/`](upstream.txt) has the source of xenia-edge and the libraries, each with its own licence.

The game patches have no licence, so they are neither in this repository nor in its releases. xenia-edge's patch for the
console's dashboard is left out too, since it holds a script of Microsoft's.

It has no system software, fonts or programs of Microsoft's in it, and no games. Xbox 360 is a trademark of Microsoft, which has no part in this
project.
