#!/bin/bash
# Tests that need no game, display or graphics card, of what scripts/build.sh --fast x86_64 made. A minute or two.
set -u
cd "$(dirname "$0")/.." || exit 1
bin=build/fast/bin/Linux failed=0
bad() { echo "FAILED: $*"; failed=1; }

# In a network of its own, with a cable's interface and a VPN's
unshare --map-current-user --keep-caps -n bash -c '
    ip link set lo up
    ip link add cable type veth peer name other; ip addr add 10.9.0.1/24 dev cable
    ip link add wg0 type veth peer name far; ip addr add 10.8.0.1/24 dev wg0
    for each in cable other wg0 far; do ip link set $each up; done
    exec timeout 60 "$1"' - "$bin/xenia-pogue-network-test" || bad "the network"

# Two networks joined by a link that has no broadcasts and carries 1280 bytes at once. Only one side is given the other's address,
# where there are two consoles
unshare --map-current-user --keep-caps -n bash -c '
    export LAN_TEST_TAILSCALE=/nonexistent
    unshare -n sleep 60 & far=$!
    trap "kill $far" EXIT
    until [ "$(readlink /proc/$far/ns/net)" != "$(readlink /proc/$$/ns/net)" ]; do sleep 0.05; done
    ip link add dev wire type veth peer name wire netns $far
    away() { nsenter -t $far -n "$@"; }
    ip addr add 10.7.0.1/32 dev wire; ip link set wire mtu 1280 up; ip link set lo up; ip route add 10.7.0.2 dev wire src 10.7.0.1
    away ip addr add 10.7.0.2/32 dev wire; away ip link set wire mtu 1280 up; away ip link set lo up
    away ip route add 10.7.0.1 dev wire src 10.7.0.2
    ip route add 10.7.0.3 dev wire src 10.7.0.1; away ip addr add 10.7.0.3/32 dev wire
    away "$1" once 4 & once=$!
    sleep 1; "$1" once 5 10.7.0.2
    wait $once; once=$?
    away "$1" ask 10.7.0.1 10.7.0.2 10.7.0.3 & ask=$!
    sleep 0.3
    away "$1" meet 2 2 & other=$!
    away "$1" meet 3 2 & third=$!
    "$1" meet 1 2 10.7.0.2; one=$?
    wait $other; two=$?
    wait $third; two=$((two | $?))
    # (once the consoles have gone there is nobody to answer)
    wait $ask; asked=$?
    exit $((one | two | asked << 1 | once << 2))' - "$PWD/$bin/xenia-pogue-network-test" || bad "a network without broadcasts ($?)"

# Two computers with two consoles each: on a network, and over a VPN that has no broadcasts and room for many others
for kind in cable vpn; do
    unshare --map-current-user --keep-caps -n bash -c '
        export LAN_TEST_TAILSCALE=/nonexistent
        unshare -n sleep 60 & far=$!
        trap "kill $far" EXIT
        until [ "$(readlink /proc/$far/ns/net)" != "$(readlink /proc/$$/ns/net)" ]; do sleep 0.05; done
        away() { nsenter -t $far -n "$@"; }
        ip link add cable type veth peer name cable netns $far
        ip addr add 10.9.0.1/24 dev cable; away ip addr add 10.9.0.2/24 dev cable
        for each in lo cable; do ip link set $each up; away ip link set $each up; done
        if [ $2 = vpn ]; then
            export LAN_TEST_INTERFACES=vpn
            { ip link add vpn type wireguard && away ip link add vpn type wireguard && one=$(wg genkey) && two=$(wg genkey); } 2> /dev/null || exit 77
            wg set vpn listen-port 51820 private-key <(echo $one) peer $(wg pubkey <<< $two) allowed-ips 10.7.0.2/32 endpoint 10.9.0.2:51820
            away wg set vpn listen-port 51820 private-key /dev/stdin peer $(wg pubkey <<< $one) allowed-ips 10.7.0.1/32 endpoint 10.9.0.1:51820 <<< $two
            ip addr add 10.7.0.1/24 dev vpn; away ip addr add 10.7.0.2/24 dev vpn
            ip link set vpn up; away ip link set vpn up
            # (up before anyone plays: two ends that both begin in the same millisecond can miss each other for a long time)
            until wg show vpn latest-handshakes | grep -q "[1-9][0-9]*$"; do echo > /dev/udp/10.7.0.2/9; sleep 0.2; done 2> /dev/null
        fi
        consoles=()
        for each in 1 2; do "$1" meet $each 3 & consoles+=($!); away "$1" meet 1$each 3 & consoles+=($!); done
        bad=0; for each in "${consoles[@]}"; do wait $each || bad=1; done
        exit $bad' - "$PWD/$bin/xenia-pogue-network-test" $kind; status=$?
    if [ $status = 77 ]; then echo "(not tried: two computers with two consoles each over a VPN, which needs WireGuard)"
    elif [ $status != 0 ]; then bad "two computers with two consoles each ($kind)"; fi
done

# Two computers whose players have the same name: it goes to the one that was there first, or else to the one with the lower number.
# Each console is COMPUTER:NUMBER:NAME:PLAYERS:WAIT, and what they are called in the end is EXPECTED.
# (Of more than two, only the one that keeps the name is certain: the others' numbers go by who hears whom first)
named() { # cable|vpn EXPECTED CONSOLE...
    local kind=$1 expected=$2 got; shift 2
    got=$(unshare --map-current-user --keep-caps -n bash -c '
        export LAN_TEST_TAILSCALE=/nonexistent
        test=$1 kind=$2; shift 2
        unshare -n sleep 60 & far=$!
        trap "kill $far" EXIT
        until [ "$(readlink /proc/$far/ns/net)" != "$(readlink /proc/$$/ns/net)" ]; do sleep 0.05; done
        away() { nsenter -t $far -n "$@"; }
        ip link add cable type veth peer name cable netns $far
        ip addr add 10.9.0.1/24 dev cable; away ip addr add 10.9.0.2/24 dev cable
        for each in lo cable; do ip link set $each up; away ip link set $each up; done
        if [ $kind = vpn ]; then
            export LAN_TEST_INTERFACES=vpn
            { ip link add vpn type wireguard && away ip link add vpn type wireguard && one=$(wg genkey) && two=$(wg genkey); } 2> /dev/null || { echo none; exit; }
            wg set vpn listen-port 51820 private-key <(echo $one) peer $(wg pubkey <<< $two) allowed-ips 10.7.0.2/32 endpoint 10.9.0.2:51820
            away wg set vpn listen-port 51820 private-key /dev/stdin peer $(wg pubkey <<< $one) allowed-ips 10.7.0.1/32 endpoint 10.9.0.1:51820 <<< $two
            ip addr add 10.7.0.1/24 dev vpn; away ip addr add 10.7.0.2/24 dev vpn
            ip link set vpn up; away ip link set vpn up
            # (up before anyone plays: two ends that both begin in the same millisecond can miss each other for a long time)
            until wg show vpn latest-handshakes | grep -q "[1-9][0-9]*$"; do echo > /dev/udp/10.7.0.2/9; sleep 0.2; done 2> /dev/null
        fi
        work=$(mktemp -d) consoles=() i=0
        for each; do
            IFS=: read -r computer number name players wait <<< "$each"
            run=; [ $computer = 2 ] && run=away
            (sleep $wait; $run "$test" named $number "$name" $players $((9 - wait))) > "$work/$i" & consoles+=($!); i=$((i + 1))
        done
        wait "${consoles[@]}"
        cat "$work"/* | paste -sd"|"
        rm -r "$work"' - "$PWD/$bin/xenia-pogue-network-test" $kind "$@")
    [ $# -le 2 ] || got=${got%%|*}$(tr '|' '\n' <<< "|${got#*|}" | sort | paste -sd'|')
    if [ "$got" = none ]; then echo "(not tried: equal names over a VPN, which needs WireGuard)"
    elif [ "$got" != "$expected" ]; then bad "equal names ($kind, $*): $got, not $expected"; fi
}
said=$(
    for kind in cable vpn; do
        named $kind "Ann|Ann 2" 1:1:Ann:1:0 2:2:Ann:1:0 &
        named $kind "Ann 2|ANN" 1:2:Ann:1:0 2:1:ANN:1:0 &
        named $kind "Ann|Ann 2" 1:1:Ann:1:0 2:2:Ann:1:4 &
        named $kind "Ann|Ann 2" 1:2:Ann:1:0 2:1:Ann:1:4 &
        named $kind "Ann,Ann 2|Ann 3,Ann 4" 1:1:Ann:2:0 2:2:Ann:2:0 &
    done
    named cable "Ann|Ann 2|Ann 3|Ann 4" 1:1:Ann:1:0 1:2:Ann:1:0 2:3:Ann:1:0 2:4:Ann:1:0 &
    wait)
[ -z "$said" ] || sort -u <<< "$said"
[[ $said != *FAILED* ]] || failed=1

"$bin/xenia-pogue" launch /nonexistent --set system_link=maybe > /dev/null 2>&1; [ $? = 2 ] || bad "a setting that isn't on or off"
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
for value in on off; do
    XENIA_POGUE_DATA=$work "$bin/xenia-pogue" launch /nonexistent --set system_link=$value > /dev/null 2>&1
    [ $? = 1 ] || bad "system_link=$value"
done
"$bin/xenia-pogue" launch /nonexistent --set internet=maybe > /dev/null 2>&1; [ $? = 2 ] || bad "an internet setting that isn't on or off"
for value in on off; do
    XENIA_POGUE_DATA=$work "$bin/xenia-pogue" launch /nonexistent --set internet=$value > /dev/null 2>&1
    [ $? = 1 ] || bad "internet=$value"
done
for value in on off; do
    XENIA_POGUE_DATA=$work "$bin/xenia-pogue" launch /nonexistent --only-players --set only_players=$value > /dev/null 2>&1
    [ $? = 1 ] || bad "only_players=$value"
done
for value in "Player 2" Abcdefghijklmno ""; do
    XENIA_POGUE_DATA=$work "$bin/xenia-pogue" launch /nonexistent --set player_name="$value" > /dev/null 2>&1
    [ $? = 1 ] || bad "player_name=$value"
done
"$bin/xenia-pogue" update now 2> /dev/null; [ $? = 2 ] || bad "update takes nothing else"
mkdir -p "$work/pogue/xbox360/runtime"; cp "$bin/xenia-pogue" "$work/pogue/xbox360/runtime/"
[ "$("$work/pogue/xbox360/runtime/xenia-pogue" update 2>&1; echo $?)" = "xenia-pogue: this one belongs to Pogue, which updates it
1" ] || bad "update of Pogue's own copy"
mkdir "$work/names"
unshare --map-current-user -n timeout 60 "$bin/xenia-pogue-names-test" "$work/names" || bad "the players' names"
for value in Abcdefghijklmnop "2 players" "Two  spaces" Zoë; do
    "$bin/xenia-pogue" launch /nonexistent --set player_name="$value" > /dev/null 2>&1; [ $? = 2 ] || bad "a name that no profile can have: $value"
done
"$bin/xenia-pogue" settings | python3 -c 'import json, sys
assert {s["name"] for s in json.load(sys.stdin)} == {"system_link", "internet", "lan_peers", "only_players", "player_name"}' || bad "the settings"
timeout 60 "$bin/xenia-pogue-lock-test" || bad "the lock of a fiber that changed threads"
# A crash of the emulator itself is in the log, and the program ends by the same signal; a fault it claims leaves nothing
mkdir "$work/crash"
"$bin/xenia-pogue-crash-test" "$work/crash/log" claimed; [ $? = 0 ] && [ "$(cat "$work/crash/log")" = "i> the run" ] || bad "a fault the emulator claims"
"$bin/xenia-pogue-crash-test" "$work/crash/log" fiber && grep -qx "x> the callers at the host crash on a fiber thread:" "$work/crash/log" &&
    grep -q '^  xenia-pogue-crash-test+0x' "$work/crash/log" || bad "the callers of a crash on a fiber"
for each in null:139:SIGSEGV abort:134:SIGABRT fpe:136:SIGFPE; do
    IFS=: read -r how status name <<< "$each"
    said=$(ulimit -c 0; exec 2>&1; "$bin/xenia-pogue-crash-test" "$work/crash/log" $how; exit $?); got=$?
    [ $got = $status ] && grep -qx "xenia-pogue: the game crashed" <<< "$said" && [ "$(grep -c '^x> crashed: ' "$work/crash/log")" = 1 ] &&
        grep -q "^x> crashed: signal $((status - 128)) ($name) at " "$work/crash/log" && grep -q '^x> in .*+0x' "$work/crash/log" &&
        grep -q '^  xenia-pogue-crash-test+0x' "$work/crash/log" || bad "a crash of the emulator ($how, $got)"
done
mkdir "$work/files"
unshare --map-current-user --keep-caps -n bash -c 'ip link set lo up; ip route add 224.0.0.0/4 dev lo; exec "$@"' - "$bin/xenia-pogue-files-test" "$work/files" || bad "damaged files"
unshare --map-current-user --keep-caps -n bash -c 'ip link set lo up; exec "$@"' - timeout 60 tests/web.py "$bin"; status=$?
if [ $status = 77 ]; then echo "(not tried: web requests, which needs openssl)"
elif [ $status != 0 ]; then bad "web requests"; fi
tests/content.py "$bin" || bad "downloadable content"
mkdir -p "$work/clash/patches"
printf 'title_name = "G"\ntitle_id = "12345678"\nhash = "0123456789ABCDEF"\n[[patch]]\nname = "A"\nis_enabled = false\n[[patch.be8]]\naddress = 0x82000000\nvalue = 1\n[[patch]]\nname = "B"\nis_enabled = true\n[[patch.be8]]\naddress = 0x82000000\nvalue = 2\n' > "$work/clash/patches/12345678 - G.patch.toml"
XENIA_POGUE_DATA=$work/clash "$bin/xenia-pogue" patches 12345678 0123456789ABCDEF | python3 -c 'import json, sys
assert [(p["name"], p["default"], p["clashes"]) for p in json.load(sys.stdin)] == [("A", False, ["B"]), ("B", True, ["A"])]' || bad "the list of patches"
tests/players.py "$bin"; status=$?
if [ $status = 77 ]; then echo "(not tried: a player each, which needs a C compiler and user namespaces)"
elif [ $status != 0 ]; then bad "a player each"; fi
tests/part.py "$bin"; status=$?
if [ $status = 77 ]; then echo "(not tried: a part of the screen, which needs Xvfb)"
elif [ $status != 0 ]; then bad "a part of the screen"; fi
tests/icon.py "$bin"; status=$?
if [ $status = 77 ]; then echo "(not tried: the window's picture and what the desktop knows it by, which needs Xvfb and xprop)"
elif [ $status != 0 ]; then bad "the window's picture and what the desktop knows it by"; fi
tests/late.sh "$bin"; status=$?
if [ $status = 77 ]; then echo "(not tried: a window whose first event is late, which needs a C compiler, libdecor, user namespaces and gamescope with a graphics card)"
elif [ $status != 0 ]; then bad "a window whose first event is late"; fi
[ $failed = 0 ] && echo "all passed"
exit $failed
