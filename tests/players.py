#!/usr/bin/python3
"""Several copies at once, a player each. usage: tests/players.py FOLDER_OF_PROGRAMS
The controllers are made up (pads.c) and nothing outside sees them: /dev/input and /sys/class/input are folders of this test's own.
Ends with 77 where that can't be. No display: SDL's dummy one, with the windows hidden, so none is in front."""
import atexit
import collections
import glob
import json
import os
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

if os.environ.get('PADS_ALONE') != '1':
    alone = ['unshare', '--map-current-user', '--keep-caps', '-m', 'bash', '-c',
             'mount -t tmpfs none /dev/input && mount -t tmpfs none /sys/class/input || exit 77; PADS_ALONE=1 exec "$@"', '-']
    if not shutil.which('cc') or subprocess.run([*alone, 'true'], stderr=subprocess.DEVNULL).returncode:
        sys.exit(77)
    os.execvp(alone[0], [*alone, sys.executable, *sys.argv])

folder, failed, copies = sys.argv[1], [], []
KEY, ABS, FF, RUMBLE = 1, 3, 0x15, 0x50
A, B, X, VIEW = 0x130, 0x131, 0x133, 0x13A


class Pad:
    """A controller. port: where it is plugged in. Numbers from 50 on are another model."""

    def __init__(self, number, port, serial=''):
        self.number, self.port, self.open, self.rumbled = number, port, [], collections.Counter()
        self.node, self.place = f'/dev/input/event{number}', f'/sys/class/input/event{number}'
        os.makedirs(f'{self.place}/device')
        for name, text in ('uniq', serial), ('phys', f'usb-{port}/input0'):
            with open(f'{self.place}/device/{name}', 'w') as file:
                file.write(text + '\n')
        self.door = socket.socket(socket.AF_UNIX)
        self.door.bind(self.node)
        self.door.listen(50)
        threading.Thread(target=self._serve, daemon=True).start()
        os.chmod(self.node, 0o600)   # as udev does, and programs look then

    def _serve(self):
        while True:
            try:
                caller, _ = self.door.accept()
            except OSError:
                return
            self.open.append(caller)
            threading.Thread(target=self._hear, args=(caller,), daemon=True).start()

    def _hear(self, caller):
        pid = struct.unpack('iii', caller.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]
        try:
            while data := caller.recv(24):
                if len(data) == 24:
                    _, _, kind, _, value = struct.unpack('qqHHi', data)
                    self.rumbled[pid] += kind == FF and value > 0
        except OSError:
            pass
        self.open.remove(caller)
        caller.close()

    def openers(self):
        """The processes that have it open."""
        return {struct.unpack('iii', each.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0] for each in list(self.open)}

    def write(self, kind, code, value):
        data = struct.pack('qqHHi', 0, 0, kind, code, value) + struct.pack('qqHHi', 0, 0, 0, 0, 0)
        for each in list(self.open):
            try:
                each.sendall(data)
            except OSError:
                pass

    def press(self, *buttons):
        for down in (1, 0):
            for button in buttons:
                self.write(KEY, button, down)
            time.sleep(0.25)

    def unplug(self):
        os.remove(self.node)
        shutil.rmtree(self.place)
        self.door.shutdown(socket.SHUT_RDWR)
        for each in list(self.open):
            try:
                each.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass


class Copy:
    def __init__(self, *args):
        self.lines = []
        self.program = subprocess.Popen([f'{folder}/xenia-pogue-players-test', *args], stdout=subprocess.PIPE,
                                        stderr=subprocess.DEVNULL, text=True, env=ENV)
        copies.append(self)
        threading.Thread(target=lambda: self.lines.extend(iter(self.program.stdout.readline, '')), daemon=True).start()
        self.wait('ready')

    def wait(self, what, seconds=10):
        end = time.time() + seconds
        while time.time() < end:
            if any(what in line for line in self.lines):
                return True
            time.sleep(0.02)
        return False

    def heard(self):
        """What it has said since the last time."""
        time.sleep(0.3)
        lines, self.lines[:] = [line.strip() for line in self.lines], []
        return lines


def check(name, good, *more):
    if not good:
        failed.append(name)
        print('FAILED:', name, *more, file=sys.stderr)


def listed():
    return [each['id'] for each in json.loads(subprocess.run([f'{folder}/xenia-pogue', 'controllers'], env=ENV,
                                                             capture_output=True, text=True).stdout)]


ENV = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy', 'SDL_JOYSTICK_DISABLE_UDEV': '1',
       'SDL_JOYSTICK_HIDAPI': '0'}
work = tempfile.mkdtemp()
atexit.register(shutil.rmtree, work, True)
atexit.register(lambda: [copy.program.kill() for copy in copies])
subprocess.run(['cc', '-shared', '-fPIC', '-O1', '-o', f'{work}/pads.so', f'{os.path.dirname(os.path.abspath(__file__))}/pads.c'], check=True)
ENV['LD_PRELOAD'] = f'{work}/pads.so'
ENV['XDG_RUNTIME_DIR'] = work   # where the copies tell each other whose the controllers are
# Numbered as their device files are, not as they were plugged in
third, first, second, other = Pad(12, 3), Pad(3, 1), Pad(7, 2), Pad(50, 4)
time.sleep(1)
ids = listed()
like = ids[0]
check('the same controllers are numbered', ids == [like, like + '#2', like + '#3', ids[3]] and '#' not in ids[3], ids)

log = f'{work}/log'
one = Copy('--only-players', '--player', f'{like}=1', '--log', log)
two = Copy('--only-players', '--player', f'{like}#2=1')
keys = Copy('--only-players', '--player', 'keyboard=1')
none = Copy('--only-players')
earlier = Copy()
free = Copy()
everyone = [one, two, keys, none, free, earlier]
said = [copy.heard() for copy in everyone]
check('nobody is in front', all('ready, not in front' in lines for lines in said), said)


def woken(copy, seconds=2):
    """How often each of its threads woke up in that time, and for how many hundredths of a second it ran."""
    def count():
        threads = {}
        for path in glob.glob(f'/proc/{copy.program.pid}/task/*/status'):
            with open(path) as file:
                lines = dict(line.rstrip('\n').split(':\t', 1) for line in file if ':\t' in line)
            with open(path.removesuffix('us')) as file:
                times = file.read().rsplit(')', 1)[1].split()[11:13]
            woken, ran = threads.get(lines['Name'], [0, 0])
            threads[lines['Name']] = [woken + int(lines['voluntary_ctxt_switches']), ran + sum(map(int, times))]
        return threads
    before = count()
    time.sleep(seconds)
    return {name: [now - then for now, then in zip(times, before.get(name, [0, 0]))] for name, times in count().items()}


with open(log) as file:
    said = [line.split('said ')[1].split() for line in file if 'said ' in line]
check('every line is in the log', all([line[1:] for line in said if line[0] == str(thread)] ==
                                      [[str(i)] + ['x' * (i % 700)] * (i % 700 > 0) for i in range(5000)] for thread in range(4)), len(said))
times = woken(one)
check('what waits for something sleeps', all(max(times.get(name, [99])) <= 4 for name in ('Logging Writer', 'SDL Input')), times)


def answers(what, expected):
    said = [[line for line in copy.heard() if 'buttons' in line or 'menu' in line] for copy in everyone]
    check(what, [bool(lines) for lines in said] == expected, said)


first.press(A)
answers('the first is only the first copy\'s', [True, False, False, False, False, False])
second.press(A)
answers('the second is only the second copy\'s', [False, True, False, False, False, False])
third.press(A)
other.press(A)
answers('others are for the copy that was used last', [False, False, False, False, True, False])
time.sleep(1)
opened = [[pad.port for pad in (first, second, third, other) if copy.program.pid in pad.openers()] for copy in everyone]
check('only their own are open', opened == [[1], [2], [], [], [1, 2, 3, 4], [1, 2, 3, 4]], opened)
second.press(X)
other.press(X)   # (whoever has all of them plays with all as one player)
said = [[copy.program.pid for copy in everyone if pad.rumbled[copy.program.pid]] for pad in (first, second, third, other)]
check('only their own rumble', said == [[], [two.program.pid], [free.program.pid], [free.program.pid]], said, [copy.program.pid for copy in everyone])
[copy.heard() for copy in everyone]
second.press(VIEW, B)
said = [copy.heard() for copy in everyone]
check('the menu is its own player\'s', [('menu opened' in lines) for lines in said] == [False, True, False, False, False, False], said)
second.press(B)
check('and closes', 'menu closed' in two.heard())
for copy in everyone:
    copy.program.send_signal(signal.SIGUSR1)
said = [copy.heard() for copy in everyone]
check('keys are for who plays with them', [('menu opened' in lines) for lines in said] == [False, False, True, False, True, True], said)
for copy in (keys, free, earlier):
    copy.program.send_signal(signal.SIGUSR1)
[copy.heard() for copy in everyone]


def unplug(*pads):
    for pad in pads:
        pad.unplug()
    time.sleep(2)   # the menu waits a moment for it to come back
    said = [copy.heard() for copy in everyone]
    check('unplugged', [('player 1 has none' in lines) for lines in said[:2]] == [first in pads, second in pads], said)
    # The menu says so
    check('only its own copy opens the menu', [('menu opened' in lines) for lines in said[:4]] ==
          [first in pads, second in pads, False, False], said)


def plugged(pad, copy):
    check('back', copy.wait('player 1 has a device'), copy.lines)
    pad.press(B)
    [each.heard() for each in everyone]


def waits(pad, what):
    time.sleep(1.5)
    pad.press(A)
    said = [copy.heard() for copy in everyone]
    check(what, not any('has a device' in line or 'buttons' in line for lines in said[:2] for line in lines) and
          not pad.openers() & {one.program.pid, two.program.pid}, said)


# Unplugged and plugged in again, elsewhere too
unplug(first)
first = Pad(20, 9)
plugged(first, one)
first.press(A)
answers('back with its own copy', [True, False, False, False, False, False])
# Two away, and the second comes back first, where it was
unplug(first, second)
second = Pad(21, 2)
plugged(second, two)
second.press(A)
answers('the second comes back first', [False, True, False, False, False, False])
first = Pad(22, 5)
plugged(first, one)
first.press(A)
answers('then the first', [True, False, False, False, False, False])
# Two away, and one comes back where neither was: nobody can tell which, so it waits for the other
unplug(first, second)
second = Pad(23, 8)
waits(second, 'one that may be either waits')
second.unplug()
time.sleep(1)
second = Pad(24, 8)
waits(second, 'and still does when it is plugged in again')
first = Pad(25, 7)
check('the first copy has one again', one.wait('player 1 has a device'))
plugged(first, two)
second.press(B)
[each.heard() for each in everyone]
first.press(A)
answers('both are back, in the order of their places', [False, True, False, False, False, False])
second.press(A)
answers('and the other', [True, False, False, False, False, False])
print('players:', 'all passed' if not failed else f'{len(failed)} failed')
sys.exit(1 if failed else 0)
