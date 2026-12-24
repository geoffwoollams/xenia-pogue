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
There is one for x86_64 and one for ARM64. The ARM64 one has only been tried under emulation so far, not on an ARM computer.

## Using it

```
xenia-pogue launch "My Game.iso"
```

It takes a disc image (`.iso`, `.zar`), a folder with a `default.xex` in it, or a Games on Demand or Xbox Live Arcade package.
F11 or Alt+Enter goes in and out of full screen.

The [wiki](https://github.com/geoffwoollams/xenia-pogue/wiki) has the rest:

- [Using it without Pogue](https://github.com/geoffwoollams/xenia-pogue/wiki/Using-it-without-Pogue): every command and option, games on several discs, controllers, the keyboard, folders
- [Settings](https://github.com/geoffwoollams/xenia-pogue/wiki/Settings): resolution, language and the others, game patches
- [Playing together](https://github.com/geoffwoollams/xenia-pogue/wiki/Playing-together)
- [Troubleshooting](https://github.com/geoffwoollams/xenia-pogue/wiki/Troubleshooting)

## Playing together

Games with System Link find other computers by themselves, on the same network or over a VPN such as Tailscale: start the game on
each, and choose System Link in its menu. A firewall has to let UDP ports 36020 to 36036 in.
[More about it](https://github.com/geoffwoollams/xenia-pogue/wiki/Playing-together)

## Licences

xenia-pogue's own work is under the GPL 3.0 or later ([COPYING](COPYING)), and so is the program as a whole. Xenia and
xenia-edge, which it is made from, stay under BSD 3-Clause ([LICENSE](LICENSE)).

One term is added under section 7(b) of the GPL 3: the attribution **"Based on xenia-pogue by Geoff Woollams,
https://github.com/geoffwoollams/xenia-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where.

A release has the licences of the
libraries in it in `THIRD-PARTY`, and the source of those under the LGPL (FFmpeg, mspack and pogue-overlay) beside it.
[`upstream/`](upstream.txt) has the source of xenia-edge and the libraries, each with its own licence.

Xbox 360 is a trademark of Microsoft, which has no part in this
project.
