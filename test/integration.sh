#!/bin/bash
# End-to-end test in a headless Wayland compositor (sway headless) with simulated Hyprland IPC.
# Requires: sway, grim, imagemagick, python3. Runs with its own HOME and XDG_RUNTIME_DIR.
set -uo pipefail
cd "$(dirname "$0")/.." || exit
engine="$PWD/engine/build/cosmos-engine"
make -s -C engine || exit 1
t=$(mktemp -d)
export HOME="$t/home" XDG_RUNTIME_DIR="$t/run" XDG_CONFIG_HOME="$t/home/.config"
export HYPRLAND_INSTANCE_SIGNATURE=fake COSMOS_POWER_SUPPLY="$t/power"
state="$HOME/.local/state/omarchy/current"
mkdir -p "$state" "$XDG_CONFIG_HOME/cosmos" "$t/hypr" "$t/power"
mkdir -m700 "$XDG_RUNTIME_DIR"
fails=0 sup='' sway='' hypr=''
cleanup() { kill $sup $sway $hypr 2>/dev/null; wait 2>/dev/null; rm -rf "$t"; }
trap cleanup EXIT
ok() { printf 'ok    %s\n' "$1"; }
bad() { printf 'FAIL  %s\n' "$1"; fails=$((fails + 1)); }
check() { local m="$1"; shift; if "$@"; then ok "$m"; else bad "$m"; fi; }
until_ok() { local n="$1"; shift; for ((i = 0; i < n * 10; i++)); do "$@" && return 0; sleep .1; done; return 1; }
child() { pgrep -P "$sup" 2>/dev/null; }
drawing() { [[ -n $(child) && -f $XDG_RUNTIME_DIR/cosmos/status ]]; }
stopped() { [[ -z $(child) ]]; }
has() { grep -q "$1" "$XDG_RUNTIME_DIR/cosmos/status" 2>/dev/null; }
cpu() { awk '{print $14 + $15}' "/proc/$(child)/stat"; }
shot() { grim "$t/$1.png"; }
# Bright bluish disc in the center, near-black corner: it is the Magnetar, nothing else.
magnetar_on() {
  convert "$t/$1.png" -format '%[fx:p{320,180}.b>0.6 && p{255,180}.b>1.5*p{255,180}.r && mean<0.2 && mean>0.02]' info: | grep -qx 1
}
pick() { ln -nsf "/x/theme/backgrounds/$1" "$state/background"; }

monitors() { echo "[{\"name\":\"HEADLESS-1\",\"width\":640,\"height\":360,\"x\":0,\"y\":0,\"scale\":1,\"activeWorkspace\":{\"id\":1}$1}]" >"$t/hypr/monitors.json"; }
event() { echo "$1" >"$t/hypr/events"; }
monitors ''
echo '[]' >"$t/hypr/clients.json"
echo '{"option":"animations:enabled","bool":true}' >"$t/hypr/anim.json"
mkfifo "$t/hypr/events"
python3 test/fake_hypr.py "$XDG_RUNTIME_DIR/hypr/fake" "$t/hypr" & hypr=$!

printf 'output * resolution 640x360\n' >"$t/sway"
WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman sway -c "$t/sway" >"$t/sway.log" 2>&1 & sway=$!
until_ok 10 test -S "$XDG_RUNTIME_DIR/wayland-1" || { bad "sway did not start"; tail "$t/sway.log"; exit 1; }
export WAYLAND_DISPLAY=wayland-1
printf 'quality = high\nfps_high = 20\nfps_eco = 10\nfade_in = 0.2\n' >"$XDG_CONFIG_HOME/cosmos/cosmos.conf"

pick 1-tokyo.webp
"$engine" --daemon 2>"$t/log" & sup=$!
sleep 1
check "with another theme the engine draws nothing" stopped
rss=$(awk '/VmRSS/ {print $2}' "/proc/$sup/status")
check "supervisor idles light (${rss} KiB)" test "$rss" -lt 6000

pick 1-magnetar-live.webp
check "picking the background starts the engine" until_ok 15 drawing
sleep 2; shot a
check "star visible on screen" magnetar_on a
sleep 2; shot b
check "the image moves" test "$(convert "$t/a.png" "$t/b.png" -compose difference -composite -threshold 2% -colorspace gray -format '%[fx:int(mean*w*h)]' info:)" -gt 500
"$engine" --daemon 2>/dev/null
check "second instance refused" test "$(pgrep -fc "^$engine --daemon")" = 1
check "a single renderer" test "$(child | wc -l)" = 1

quiet() { local c0 c1; c0=$(cpu); sleep 3; c1=$(cpu); ((c1 - c0 <= 2)); }
echo '[{"workspace":{"id":1},"fullscreen":2,"at":[0,0],"size":[640,360]}]' >"$t/hypr/clients.json"
event 'fullscreen>>1'
sleep 1
check "fullscreen: engine pauses (zero CPU)" quiet
echo '[]' >"$t/hypr/clients.json"; event 'fullscreen>>0'; sleep .5
c0=$(cpu); sleep 2
check "leaving fullscreen resumes" test "$(cpu)" -gt $((c0 + 5))

monitors ',"solitaryBlockedBy":["WINDOWED","LOCK"]'; event 'activewindow>>,'; sleep 1
check "lock: engine pauses (zero CPU)" quiet
check "status explains the reason" has 'locked'
monitors ''; event 'activewindow>>,'; sleep .5

echo '{"bool":false}' >"$t/hypr/anim.json"; event 'configreloaded>>'; sleep 2; shot off
check "animations off: the engine leaves and shows the still" test "$(convert "$t/off.png" -format '%k' info:)" = 1
check "and uses no CPU" quiet
check "status explains the reason (animations)" has 'animations-off'
echo '{"bool":true}' >"$t/hypr/anim.json"; event 'configreloaded>>'; sleep 2.5; shot on
check "animations back on: the engine returns" magnetar_on on

export first; first=$(child)
event 'openlayer>>omarchy-background'; sleep 2.5; shot c
check "shell restarted: surface recreated, same process" eval '[[ $(child) == "$first" ]] && magnetar_on c'

printf 'quality = eco\nfps_eco = 7\nfade_in = 0.2\n' >"$XDG_CONFIG_HOME/cosmos/cosmos.conf"
check "config applies on save, without restarting" until_ok 8 has 'quality=eco'
sleep 4.5
check "FPS limit honored ($(sed -n 's/^fps=//p' "$XDG_RUNTIME_DIR/cosmos/status") ≤ 7.5)" \
  awk -F= '/^fps=/ {exit !($2 > 3 && $2 <= 7.5)}' "$XDG_RUNTIME_DIR/cosmos/status"

kill -KILL "$(child)"
check "killed renderer comes back on its own" until_ok 8 drawing
swaymsg -s "$(ls "$XDG_RUNTIME_DIR"/sway-ipc.*)" output HEADLESS-1 resolution 800x450 >/dev/null
check "resolution change" until_ok 10 has '800x450'
swaymsg -s "$(ls "$XDG_RUNTIME_DIR"/sway-ipc.*)" create_output >/dev/null
check "second monitor plugged in later" until_ok 10 has 'HEADLESS-2'

echo 'quality = static' >"$XDG_CONFIG_HOME/cosmos/cosmos.conf"
check "quality static stops the engine" until_ok 5 stopped
echo 'on_battery = static' >"$XDG_CONFIG_HOME/cosmos/cosmos.conf"
check "and comes back" until_ok 5 drawing
mkdir "$t/power/BAT0"; echo Battery >"$t/power/BAT0/type"; echo Discharging >"$t/power/BAT0/status"
check "on_battery static stops on battery" until_ok 9 stopped
rm -r "$t/power/BAT0"
check "back on AC power" until_ok 9 drawing

for scene in 2-blackhole 3-helix 4-sombrero; do
  pick "$scene-live.webp"
  check "switches to the ${scene#*-} scene" until_ok 40 has "scene=${scene#*-}"
  check "  a single renderer" test "$(child | wc -l)" = 1
  sleep 3; shot s
  check "  draws" test "$(convert "$t/s.png" -format '%[fx:maxima>0.6 && mean>0.01 && mean<0.35]' info:)" = 1
done
pick 1-magnetar.webp
check "changing the background stops the renderer" until_ok 5 stopped
check "on-disk state cleaned up" test ! -e "$XDG_RUNTIME_DIR/cosmos/status"
pick 1-magnetar-live.webp; until_ok 5 drawing
r=$(child); kill -TERM "$sup"; wait "$sup"; rc=$?
check "clean shutdown (code $rc), no orphans" test "$rc" = 0 -a ! -d "/proc/$r"
echo; grep '^cosmos' "$t/log"
((fails == 0)) && echo "all good" || echo "$fails failure(s)"
exit $((fails > 0))
