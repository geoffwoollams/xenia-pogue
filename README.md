<p align="center"><img src=".github/xenia-pogue.svg" width="128" alt=""></p>

<h1 align="center">xenia-pogue</h1>

<p align="center"><i>Xbox 360 games for Pogue.</i></p>

Runs Xbox 360 games for [Pogue](https://github.com/geoffwoollams/pogue). It is
[xenia-edge](https://github.com/has207/xenia-edge) without its interface: no menus, launcher or settings window. The game
opens in a window of its own, with its own name, and the program ends when the game does.

It has the same title bar and in-game menu as Pogue's other runners. View+B on a controller, Shift+Esc or the title bar's
menu button opens the menu: pause, volume, screenshot and quit. In full screen the title bar slides down when the mouse
reaches the top.

It is one program of about 28 MB for 64-bit Linux (glibc 2.35 or later), and needs a graphics card with Vulkan.
It is for x86-64 processors with AVX.

## Using it

```
xenia-pogue launch "My Game.iso"
```

It takes a disc image (`.iso`, `.zar`), a folder with a `default.xex` in it, or a Games on Demand or Xbox Live Arcade package.
F11 or Alt+Enter goes in and out of full screen.

Downloadable content and updates are used from where they are, and never changed: `--content FILE` when a game is started, or a folder with several.
A disc that only installs such content is given in the same way.
`xenia-pogue content list` says what a file or folder has, and with `--game GAME` whether it fits that game. With `--discs` it looks on discs too.
`xenia-pogue content install FILE` puts a copy on the console's hard disk instead, for every start.
`xenia-pogue content installed` shows them, and `xenia-pogue content remove` takes one away again. In Pogue, drop them on the window.

`xenia-pogue update` gets the newest release and puts it in place of this one; saves and settings stay. Pogue updates
the copy it has by itself.

The [wiki](https://github.com/geoffwoollams/xenia-pogue/wiki) has the rest:

- [Using it without Pogue](https://github.com/geoffwoollams/xenia-pogue/wiki/Using-it-without-Pogue): every command and option, games on several discs, controllers, the keyboard, folders
- [Settings](https://github.com/geoffwoollams/xenia-pogue/wiki/Settings): resolution, language and the others, game patches
- [Playing together](https://github.com/geoffwoollams/xenia-pogue/wiki/Playing-together)
- [Troubleshooting](https://github.com/geoffwoollams/xenia-pogue/wiki/Troubleshooting)

## Playing together

Games with System Link find other computers by themselves, on the same network or over a VPN such as Tailscale: start the game on
each, and choose System Link in its menu. A firewall has to let UDP ports 36020 to 36036 in.
[More about it](https://github.com/geoffwoollams/xenia-pogue/wiki/Playing-together)

## Compared to xenia-edge

- A game starts from Pogue or with one command, without menus or a launcher, and the resolution suits your graphics card.
- System Link finds other computers on a local network or a VPN with nothing to set up, also between several copies on one computer, and
  each player has a name of their own.
- Games are cut off from the internet unless you let one use it.
- Repaired, among others: a graphics card lost as a match starts, wrong shapes drawn from reused geometry, and damaged achievement files,
  which are mended or kept aside.
- Less waking of the processor: about a fifth fewer times a second while playing one game, and much fewer while paused.
- Damaged programs, updates, discs, packages and databases are refused, and a game can't write outside its own folders.

## Thanks

To the developers of [Xenia](https://github.com/xenia-project/xenia), and to [has207](https://github.com/has207) and everyone who makes
[xenia-edge](https://github.com/has207/xenia-edge). To the makers of [XeniOS](https://github.com/xenios-jp/XeniOS) and
[Xenia Canary](https://github.com/xenia-canary/xenia-canary), where some of the repairs come from. To the authors of the
[game patches](https://github.com/xenia-canary/game-patches), of [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB),
of FFmpeg, SDL and the other libraries.

## Licences

xenia-pogue's own work is under the GPL 3.0 or later ([COPYING](COPYING)), and so is the program as a whole. Xenia and
xenia-edge, which it is made from, and the repairs from XeniOS and Xenia Canary stay under BSD 3-Clause ([LICENSE](LICENSE)).

One term is added under section 7(b) of the GPL 3: the attribution **"Based on xenia-pogue by Geoff Woollams,
https://github.com/geoffwoollams/xenia-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where.

A release has the licences of the
libraries in it in `THIRD-PARTY`, and the source of those under the LGPL (FFmpeg, mspack and pogue-overlay) beside it.
[`upstream/`](upstream.txt) has the source of xenia-edge and the libraries, each with its own licence.

Xbox 360 is a trademark of Microsoft, which has no part in this
project.
