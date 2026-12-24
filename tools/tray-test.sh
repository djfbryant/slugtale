#!/bin/bash
# Drives the tray icon of ./slugtale on a private session bus, with a fake watcher:
#
#     dbus-run-session -- tools/tray-test.sh [--ui]
#
# Without --ui the daemon runs headless. With --ui it draws in a headless nested sway.
# Needs the speech model, ~/src/transcribe.cpp/samples/jfk.wav, python-gobject and busctl.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
wav=${WAV:-$HOME/src/transcribe.cpp/samples/jfk.wav}

# Refuse the desktop's own bus: this test registers a watcher and quits daemons.
case ${DBUS_SESSION_BUS_ADDRESS:-} in
    "" | *"/run/user/$(id -u)/bus"*) echo "run me under dbus-run-session" >&2; exit 2 ;;
esac

work=$(mktemp -d)
export SLUGTALE_SOCKET=$work/slugtale.sock
# Never the user's settings.
export XDG_CONFIG_HOME=$work/config
failures=0
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null; done
    wait 2>/dev/null
    rm -rf "$work"
}
trap cleanup EXIT

check() { # description, expected substring, actual
    if [[ $3 == *"$2"* ]]; then
        printf 'PASS %s: %s\n' "$1" "$3"
    else
        printf 'FAIL %s: wanted %q in: %s\n' "$1" "$2" "$3"
        failures=$((failures + 1))
    fi
}
until_in() { # file, substring
    for _ in $(seq 150); do
        grep -qF -- "$2" "$1" 2>/dev/null && return 0
        sleep 0.1
    done
    echo "FAIL timed out waiting for '$2' in $1:"
    cat "$1"
    failures=$((failures + 1))
    return 1
}

flags=(--audio-file "$wav" --dry-run)
if [[ ${1:-} == --ui ]]; then
    mkdir -m 700 "$work/run"
    export XDG_RUNTIME_DIR=$work/run
    unset WAYLAND_DISPLAY DISPLAY SWAYSOCK HYPRLAND_INSTANCE_SIGNATURE
    printf 'output HEADLESS-1 resolution 1280x720\n' >"$work/sway.conf"
    WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 sway -c "$work/sway.conf" >"$work/sway.log" 2>&1 &
    pids+=($!)
    for _ in $(seq 100); do
        WAYLAND_DISPLAY=$(cd "$XDG_RUNTIME_DIR" && ls wayland-? 2>/dev/null | head -1)
        [[ -n $WAYLAND_DISPLAY ]] && break
        sleep 0.1
    done
    export WAYLAND_DISPLAY
else
    flags+=(--no-ui)
fi

# Signals from the item, one line each.
dbus-monitor --session "type='signal',path='/StatusNotifierItem'" "type='signal',path='/MenuBar'" >"$work/signals" 2>&1 &
pids+=($!)

# The daemon starts before any watcher, as at login.
"$here/slugtale" daemon "${flags[@]}" >"$work/daemon.log" 2>&1 &
daemon=$!
pids+=($daemon)
until_in "$work/daemon.log" "listening on" || exit 1
until_in "$work/daemon.log" "no tray to show the icon in"

python3 "$here/tools/fake-watcher.py" >"$work/watcher.log" 2>&1 &
watcher=$!
pids+=($watcher)
until_in "$work/watcher.log" "watcher: registered"
check "registers when the watcher appears" "registered org.kde.StatusNotifierItem-$daemon-1" "$(cat "$work/watcher.log")"

kill $watcher; wait $watcher 2>/dev/null
python3 "$here/tools/fake-watcher.py" >"$work/watcher2.log" 2>&1 &
pids+=($!)
until_in "$work/watcher2.log" "watcher: registered"
check "registers again after the watcher restarts" "registered org.kde" "$(cat "$work/watcher2.log")"

item=org.kde.StatusNotifierItem-$daemon-1
prop() { busctl --user get-property $item /StatusNotifierItem org.kde.StatusNotifierItem "$1" 2>&1; }
menu() { busctl --user -- call $item /MenuBar com.canonical.dbusmenu "$@" 2>&1; }
layout() { menu GetLayout iias 0 -1 0; }
click() { menu Event isvu "$1" clicked s "" 0 >/dev/null; }

check Category '"ApplicationStatus"' "$(prop Category)"
check Id '"slugtale"' "$(prop Id)"
check Title '"Slugtale"' "$(prop Title)"
check Status '"Active"' "$(prop Status)"
check IconName '"slugtale"' "$(prop IconName)"
check IconThemePath "\"$HOME/.local/share/icons\"" "$(prop IconThemePath)"
check ItemIsMenu 'b false' "$(prop ItemIsMenu)"
check Menu 'o "/MenuBar"' "$(prop Menu)"
check ToolTip '"Slugtale \302\267 Idle" ""' "$(prop ToolTip)"
echo "--- GetAll"
gdbus call --session -d $item -o /StatusNotifierItem -m org.freedesktop.DBus.Properties.GetAll org.kde.StatusNotifierItem
echo "--- GetLayout"
gdbus call --session -d $item -o /MenuBar -m com.canonical.dbusmenu.GetLayout -- 0 -1 '[]'
echo "--- GetGroupProperties"
menu GetGroupProperties aias 0 0
check "menu when idle" '"Start dictation"' "$(layout)"
check "menu has Settings" '"Settings\342\200\246"' "$(layout)"
check "menu has a separator" '"separator"' "$(layout)"
check "menu has Quit" '"Quit Slugtale"' "$(layout)"
check AboutToShow 'b false' "$(menu AboutToShow i 0)"

click 1
sleep 0.5
check "Start from the menu records" recording "$("$here/slugtale" status)"
check "IconName while recording" '"slugtale-recording"' "$(prop IconName)"
check "menu while recording" '"Stop dictation"' "$(layout)"
check "ToolTip while recording" '"Slugtale \302\267 Recording"' "$(prop ToolTip)"
click 1
until_in "$work/daemon.log" "dry run, would type"
sleep 0.5
check "IconName when done" '"slugtale"' "$(prop IconName)"
check "ToolTip has the transcript, shortened" '"Last: And so' "$(prop ToolTip)"

"$here/slugtale" start >/dev/null
sleep 0.3
check "socket start shows in the tray" '"slugtale-recording"' "$(prop IconName)"
"$here/slugtale" stop >/dev/null
sleep 3

busctl --user call $item /StatusNotifierItem org.kde.StatusNotifierItem Activate ii 0 0 >/dev/null
sleep 1
# With a UI, Activate takes the same road as `slugtale settings`. Whether a window then appears is
# not checked: ui opens none in a headless nested sway (see m3-notes.md).
if [[ ${1:-} == --ui ]]; then
    check "Activate is accepted" "0 errors" "$(grep -c 'tray: error' "$work/daemon.log") errors"
    check "still answering after Activate" idle "$("$here/slugtale" status)"
else
    check "Activate without a UI is refused" "tray: error: the daemon has no UI" "$(cat "$work/daemon.log")"
fi

check "NewIcon emitted" "member=NewIcon" "$(grep -m1 'member=NewIcon' "$work/signals")"
check "NewToolTip emitted" "member=NewToolTip" "$(grep -m1 'member=NewToolTip' "$work/signals")"
check "LayoutUpdated emitted" "member=LayoutUpdated" "$(grep -m1 'member=LayoutUpdated' "$work/signals")"
echo "--- NewIcon count: $(grep -c 'member=NewIcon' "$work/signals")"

children=$(pgrep -P $daemon | tr '\n' ' ')
click 4
for _ in $(seq 100); do kill -0 $daemon 2>/dev/null || break; sleep 0.1; done
if kill -0 $daemon 2>/dev/null; then
    check "Quit stops the daemon" exited "still running"
else
    wait $daemon
    check "Quit stops the daemon" "exit 0" "exit $?"
fi
check "socket removed" gone "$([[ -e $SLUGTALE_SOCKET ]] && echo present || echo gone)"
left=""
for child in $children; do kill -0 "$child" 2>/dev/null && left+="$child "; done
check "no children left" none "${left:-none}"
check "bus name released" "false" "$(busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus NameHasOwner s $item 2>&1)"

echo "--- daemon log"
cat "$work/daemon.log"

# A failure asks for attention for a few seconds. With no PipeWire to reach, recording fails.
mkdir -m 700 "$work/no-audio"
XDG_RUNTIME_DIR=$work/no-audio "$here/slugtale" daemon --dry-run --no-ui >"$work/fail.log" 2>&1 &
failing=$!
pids+=($failing)
until_in "$work/fail.log" "listening on"
item=org.kde.StatusNotifierItem-$failing-1
"$here/slugtale" start >/dev/null
sleep 1
check "Status after a failure" '"NeedsAttention"' "$(prop Status)"
sleep 5
check "Status a little later" '"Active"' "$(prop Status)"
check "NewStatus emitted" "member=NewStatus" "$(grep -m1 'member=NewStatus' "$work/signals")"
kill $failing; wait $failing
check "SIGTERM still stops cleanly" "0" "$?"

# --no-tray puts nothing on the bus.
"$here/slugtale" daemon --audio-file "$wav" --dry-run --no-ui --no-tray >"$work/no-tray.log" 2>&1 &
quiet=$!
pids+=($quiet)
until_in "$work/no-tray.log" "listening on"
check "--no-tray owns no bus name" "0" "$(busctl --user list --no-legend | grep -c StatusNotifierItem-$quiet)"
kill $quiet; wait $quiet

# The daemon outlives its bus, and runs with none.
read -r bus_address bus_pid < <(dbus-daemon --session --fork --print-address=1 --print-pid=1 | tr '\n' ' ')
DBUS_SESSION_BUS_ADDRESS=$bus_address "$here/slugtale" daemon "${flags[@]}" >"$work/lost.log" 2>&1 &
lost=$!
pids+=($lost)
until_in "$work/lost.log" "listening on"
kill "$bus_pid"
until_in "$work/lost.log" "lost the session bus"
check "answers after losing the bus" idle "$("$here/slugtale" status)"
"$here/slugtale" start >/dev/null; "$here/slugtale" stop >/dev/null
until_in "$work/lost.log" "dry run, would type"
kill $lost; wait $lost
check "stops cleanly without a bus" "0" "$?"
DBUS_SESSION_BUS_ADDRESS=unix:path=$work/nothing "$here/slugtale" daemon "${flags[@]}" >"$work/none.log" 2>&1 &
none=$!
pids+=($none)
until_in "$work/none.log" "listening on"
check "starts without a bus" "no session bus; running without a tray icon" "$(cat "$work/none.log")"
check "answers without a bus" idle "$("$here/slugtale" status)"
kill $none; wait $none
echo "--- $failures failure(s)"
exit $((failures > 0))
