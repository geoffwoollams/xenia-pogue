#!/usr/bin/python3
"""The window as part of another program's (POGUE_WINDOW_PARENT), on a display of its own. usage: tests/part.py FOLDER_OF_PROGRAMS
Ends with 77 without Xvfb."""
import atexit
import ctypes as c
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

folder, failed = sys.argv[1], []
if not shutil.which('Xvfb'):
    sys.exit(77)
work = tempfile.mkdtemp()
atexit.register(shutil.rmtree, work, True)
read, write = os.pipe()
server = subprocess.Popen(['Xvfb', '-displayfd', str(write), '-screen', '0', '1920x1080x24', '-nolisten', 'tcp'], pass_fds=[write],
                          stderr=subprocess.DEVNULL)
atexit.register(server.kill)
os.close(write)
NAME = ':' + os.read(read, 16).decode().strip()
if NAME == ':':
    sys.exit(77)
ENV = {key: value for key, value in os.environ.items() if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
ENV |= {'DISPLAY': NAME, 'XDG_RUNTIME_DIR': work, 'SDL_VIDEO_DRIVER': 'x11', 'SDL_AUDIO_DRIVER': 'dummy',
        'SDL_WINDOW_ACTIVATE_WHEN_SHOWN': '0'}

X = c.CDLL('libX11.so.6')
W, P, I, U = c.c_ulong, c.c_void_p, c.c_int, c.c_uint
for name, result, *takes in (
        ('XOpenDisplay', P, c.c_char_p), ('XDefaultRootWindow', W, P), ('XCreateSimpleWindow', W, P, W, I, I, U, U, U, W, W),
        ('XSelectInput', I, P, W, c.c_long), ('XMapWindow', I, P, W), ('XSync', I, P, I), ('XPending', I, P), ('XNextEvent', I, P, P),
        ('XMoveResizeWindow', I, P, W, I, I, U, U), ('XSetInputFocus', I, P, W, I, W), ('XGetInputFocus', I, P, P, P), ('XFree', I, P),
        ('XQueryTree', I, P, W, P, P, P, P), ('XGetGeometry', I, P, W, P, P, P, P, P, P, P), ('XDestroyWindow', I, P, W),
        ('XInternAtom', W, P, c.c_char_p, I), ('XChangeProperty', I, P, W, W, W, I, I, P, I)):
    getattr(X, name).restype, getattr(X, name).argtypes = result, takes
MAP_REQUEST, CONFIGURE_REQUEST, SUBSTRUCTURE_REDIRECT = 20, 23, 1 << 20
display = X.XOpenDisplay(NAME.encode())
root = X.XDefaultRootWindow(display)
copies = []
atexit.register(lambda: [copy.program.kill() for copy in copies])


def check(name, good, *more):
    if not good:
        failed.append(name)
        print('FAILED: part of a screen:', name, *more, file=sys.stderr)


def children(window):
    a, b, found, count = W(), W(), c.POINTER(W)(), U()
    X.XQueryTree(display, window, c.byref(a), c.byref(b), c.byref(found), c.byref(count))
    each = [found[i] for i in range(count.value)]
    if found:
        X.XFree(found)
    return each


def place(window):
    a, x, y, width, height, border, depth = W(), I(), I(), U(), U(), U(), U()
    X.XGetGeometry(display, window, *map(c.byref, (a, x, y, width, height, border, depth)))
    return x.value, y.value, width.value, height.value


def focus():
    window, how = W(), I()
    X.XGetInputFocus(display, c.byref(window), c.byref(how))
    return window.value


class Part:
    """Shows the window put into it at its own size, and grants nothing that the window asks for."""

    def __init__(self, width, height):
        self.size, self.asked = (width, height), 0
        self.id = X.XCreateSimpleWindow(display, root, 100, 50, width, height, 0, 0, 0)
        X.XSelectInput(display, self.id, SUBSTRUCTURE_REDIRECT)
        X.XMapWindow(display, self.id)
        X.XSync(display, 0)

    def work(self):
        event = (c.c_long * 24)()
        while X.XPending(display):
            X.XNextEvent(display, event)
            kind = c.cast(event, c.POINTER(I))[0]
            if kind == MAP_REQUEST:
                for window in children(self.id):
                    X.XMoveResizeWindow(display, window, 0, 0, *self.size)
                    X.XMapWindow(display, window)
            elif kind == CONFIGURE_REQUEST:
                self.asked += 1
        X.XSync(display, 0)

    def until(self, true, seconds=15):
        end = time.time() + seconds
        while not true():
            if time.time() > end:
                return False
            self.work()
            time.sleep(0.01)
        return True

    def resize(self, width, height):
        self.size = width, height
        X.XMoveResizeWindow(display, self.id, 100, 50, width, height)
        for window in children(self.id):
            X.XMoveResizeWindow(display, window, 0, 0, width, height)
        self.work()


class Copy:
    def __init__(self, parent, *args):
        self.lines = []
        self.program = subprocess.Popen([f'{folder}/xenia-pogue-players-test', *args], stdout=subprocess.PIPE, text=True,
                                        stderr=subprocess.DEVNULL, env=ENV | {'POGUE_WINDOW_PARENT': str(parent)})
        copies.append(self)
        threading.Thread(target=lambda: self.lines.extend(iter(self.program.stdout.readline, '')), daemon=True).start()

    def said(self, what):
        return any(what in line for line in self.lines)

    def over(self):
        return self.program.poll() is not None


# Without a window manager SDL takes the keyboard for every window it shows
manager = W(X.XCreateSimpleWindow(display, root, -10, -10, 1, 1, 0, 0, 0))
for window in root, manager.value:
    X.XChangeProperty(display, window, X.XInternAtom(display, b'_NET_SUPPORTING_WM_CHECK', 0), 33, 32, 0, c.byref(manager), 1)
# Another program has the keyboard
other = X.XCreateSimpleWindow(display, root, 1500, 700, 100, 100, 0, 0, 0)
X.XMapWindow(display, other)
X.XSync(display, 0)
X.XSetInputFocus(display, other, 1, 0)

part = Part(960, 540)
before = set(children(root))
copy = Copy(part.id)
check('starts', part.until(lambda: copy.said('size ')), copy.lines)
inside = children(part.id)
check('is in the window and fills it', [place(window) for window in inside] == [(0, 0, 960, 540)], [place(window) for window in inside])
check('knows its size from the start', next((line for line in copy.lines if 'size' in line), '') == 'size 960x540\n', copy.lines)
if failed:
    sys.exit(1)
copy.program.send_signal(signal.SIGUSR2)
check('F11 and Alt+Enter are typed', part.until(lambda: copy.said('typed')))
time.sleep(0.5)
part.work()
check('F11 and Alt+Enter do nothing', children(part.id) == inside and place(inside[0]) == (0, 0, 960, 540))
for width, height in (480, 270), (960, 1080), (1920, 1080):
    part.resize(width, height)
    check(f'follows to {width}x{height}', part.until(lambda: copy.said(f'size {width}x{height}'), 5) and
          place(inside[0]) == (0, 0, width, height), copy.lines, place(inside[0]))
large = [window for window in set(children(root)) - before if place(window)[2] > 20]
check('no window beside it', not large, large)
check('the keyboard stays where it was', focus() == other)
check('asks for no other place or size', part.asked < 2, part.asked)
copy.program.terminate()
check('ends in order when it is told to', part.until(copy.over, 10) and copy.program.returncode == 0 and part.until(lambda: copy.said('closed'), 1),
      copy.program.returncode, copy.lines)

copy = Copy(part.id)
check('starts again in the same window', part.until(lambda: copy.said('size 1920x1080')), copy.lines)
X.XDestroyWindow(display, part.id)
check('ends in order with the window it is in', part.until(copy.over, 10) and copy.program.returncode == 0 and
      part.until(lambda: copy.said('closed'), 1), copy.program.returncode, copy.lines)

part = Part(960, 540)
for signal_, args, least, most in ((signal.SIGTERM, [], 0, 2.5), (signal.SIGINT, [], 0, 2.5), (signal.SIGHUP, [], 0, 2.5),
                                   (signal.SIGTERM, ['--stuck'], 1.5, 5), (signal.SIGTERM, ['--frozen'], 1.5, 5)):
    copy = Copy(part.id, *args)
    check('starts to be ended', part.until(lambda: copy.said('ready')), copy.lines)
    began = time.time()
    copy.program.send_signal(signal_)
    ended = part.until(copy.over, 10)
    took = time.time() - began
    check(f'ends by {signal_.name} {" ".join(args)}', ended and copy.program.returncode == 0 and least <= took <= most, copy.program.returncode, took)

copy = Copy(part.id, '--frozen')
check('starts to be frozen', part.until(lambda: copy.said('ready')), copy.lines)
time.sleep(4)
part.work()
check('a picture that takes long is no reason to end', not copy.over(), copy.program.returncode)
began = time.time()
X.XDestroyWindow(display, part.id)
ended = part.until(copy.over, 12)
took = time.time() - began
check('ends with its window while frozen', ended and copy.program.returncode == 0 and 1.5 <= took <= 6, copy.program.returncode, took)

for parent in 'window', '99999999':
    copy = Copy(parent)
    check(f'no window {parent}', part.until(copy.over, 10) and copy.program.returncode == 1 and part.until(lambda: copy.said('no window'), 1),
          copy.program.returncode, copy.lines)
print('part of a screen:', f'{len(failed)} failed' if failed else 'all passed')
sys.exit(bool(failed))
