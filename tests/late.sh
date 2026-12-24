#!/bin/bash
# A window opens on Wayland also when its first event has been read by another thread before libdecor looks for it (late.c).
# On a hidden desktop of its own, a headless gamescope. usage: tests/late.sh FOLDER_OF_PROGRAMS
# Ends with 77 where that can't be.
set -u
if [ "${LATE_ALONE:-}" != 1 ]; then
    for each in cc gamescope; do command -v $each > /dev/null || exit 77; done
    PATH=$PATH:/sbin:/usr/sbin ldconfig -p | grep -q libdecor-0.so.0 || exit 77
    # without this computer's controllers and network, and with X11 sockets of its own
    alone=(unshare --map-current-user --keep-caps -m -n bash -c
        'mount -t tmpfs none /dev/input && mount -t tmpfs -o mode=1777 none /tmp/.X11-unix && ip link set lo up || exit 77; LATE_ALONE=1 exec "$@"' -)
    "${alone[@]}" true 2> /dev/null || exit 77
    exec "${alone[@]}" "$0" "$@"
fi
program=$(realpath "$1")/xenia-pogue-players-test
work=$(mktemp -d); trap 'rm -rf "${work:?}"' EXIT
cc -shared -fPIC "$(dirname "$0")/late.c" -o "$work/late.so" -ldl || exit 1
mkdir -m 700 "$work/run"
# nothing of the real desktop, its sound or its D-Bus
unset DISPLAY XAUTHORITY WAYLAND_DISPLAY
export XDG_RUNTIME_DIR=$work/run HOME=$work DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent
export PIPEWIRE_REMOTE=none PULSE_SERVER=unix:/nonexistent SDL_AUDIO_DRIVER=dummy
cat > "$work/try" <<'T'
#!/bin/bash
# Says ready by itself: a signal would end the wait that this is about
touch "$1/started"
env -u DISPLAY SDL_VIDEO_DRIVER=wayland LATE_FILE="$1/late" LD_PRELOAD="$1/late.so" "$2" > "$1/out" 2> "$1/err" & program=$!
for _ in {1..100}; do grep -q ^ready "$1/out" && { touch "$1/ready"; break; }; kill -0 $program 2> /dev/null || break; sleep 0.1; done
kill -9 $program 2> /dev/null
T
chmod +x "$work/try"
timeout -k 5 40 gamescope --backend headless -W 1280 -H 800 --expose-wayland -- "$work/try" "$work" "$program" > "$work/log" 2>&1
[ -e "$work/started" ] || exit 77
if [ ! -s "$work/late" ]; then echo "late: nothing was late"; cat "$work/err"; exit 1; fi
if [ ! -e "$work/ready" ]; then echo "late: no window after 10 s"; exit 1; fi
echo "late: all passed"
