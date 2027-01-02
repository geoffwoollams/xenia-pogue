#!/usr/bin/python3
"""The window's picture and what the desktop knows it by (POGUE_OVERLAY_ICON, POGUE_OVERLAY_APP_ID), on a display of its own.
usage: tests/icon.py FOLDER_OF_PROGRAMS
Ends with 77 without Xvfb and xprop."""
import atexit
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

folder, failed = sys.argv[1], []
if not shutil.which('Xvfb') or not shutil.which('xprop'):
    sys.exit(77)
work = tempfile.mkdtemp()
atexit.register(shutil.rmtree, work, True)
read, write = os.pipe()
server = subprocess.Popen(['Xvfb', '-displayfd', str(write), '-screen', '0', '1280x800x24', '-nolisten', 'tcp'], pass_fds=[write],
                          stderr=subprocess.DEVNULL)
atexit.register(server.kill)
os.close(write)
NAME = ':' + os.read(read, 16).decode().strip()
if NAME == ':':
    sys.exit(77)
ENV = {key: value for key, value in os.environ.items()
       if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'POGUE_OVERLAY_APP_ID', 'POGUE_WINDOW_PARENT')}
ENV |= {'DISPLAY': NAME, 'XDG_RUNTIME_DIR': work, 'SDL_VIDEO_DRIVER': 'x11', 'SDL_AUDIO_DRIVER': 'dummy'}


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))


# As Pogue's pictures are: 64x64, without transparency
picture = f'{work}/picture.png'
with open(picture, 'wb') as file:
    file.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 64, 64, 8, 2, 0, 0, 0)) +
               chunk(b'IDAT', zlib.compress((b'\0' + b'\x12\x34\x56' * 64) * 64)) + chunk(b'IEND', b''))


def check(name, good, *more):
    if not good:
        failed.append(name)
        print('FAILED: the window:', name, *more, file=sys.stderr)


for given, known in ((None, 'pogue-game'), ('pogue-win.Some_game-2', 'pogue-win.Some_game-2'), ('', 'pogue-game'),
                     ('two words', 'pogue-game'), ('../elsewhere', 'pogue-game'), ('a' * 201, 'pogue-game')):
    env = ENV | {'POGUE_OVERLAY_ICON': picture} | ({} if given is None else {'POGUE_OVERLAY_APP_ID': given})
    program = subprocess.Popen([f'{folder}/xenia-pogue-players-test'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
                               env=env)
    atexit.register(program.kill)
    # (a program that never says it is ready is ended by run.sh's caller)
    ready = any(line.startswith('ready') for line in program.stdout)
    said = ''
    end = time.time() + 5
    while ready and '_NET_WM_ICON(CARDINAL)' not in said and time.time() < end:
        said = subprocess.run(['xprop', '-display', NAME, '-name', 'test', '-f', '_NET_WM_ICON', '32c', 'WM_CLASS', '_NET_WM_ICON'],
                              capture_output=True, text=True).stdout
    program.kill()
    program.wait()
    check(f'is known as {known[:30]}', f'"{known}"\n' in said, said[:200])
    check('has the picture it was given', f'_NET_WM_ICON(CARDINAL) = 64, 64, {0xff123456}, ' in said, said[:200])
print('the window:', f'{len(failed)} failed' if failed else 'all passed')
sys.exit(bool(failed))
