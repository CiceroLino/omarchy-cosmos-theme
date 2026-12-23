#!/bin/bash
# Installs, reinstalls and uninstalls in a throwaway HOME, with Omarchy's real scripts
# and a simulated systemctl. Usage: test/install.sh /path/to/omarchy
set -uo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
export OMARCHY_PATH="${1:-${OMARCHY_PATH:-/usr/share/omarchy}}"
[[ -x $OMARCHY_PATH/bin/omarchy-theme-set ]] || { echo "Omarchy not found at $OMARCHY_PATH" >&2; exit 2; }
((EUID != 0)) || { echo "run as a regular user" >&2; exit 2; }
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
export HOME="$t/h" XDG_RUNTIME_DIR="$t/run" OMARCHY_THEME_HEADLESS=1
unset XDG_CONFIG_HOME
mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$t/bin"
printf '#!/bin/bash\necho "$*" >>"%s/systemctl"\n' "$t" >"$t/bin/systemctl"
printf '#!/bin/bash\nln -nsf "$(realpath "$1")" "$HOME/.local/state/omarchy/current/background"\n' >"$t/bin/omarchy-theme-bg-set"
printf '#!/bin/bash\necho transparent\n' >"$t/bin/omarchy-hyprland-window-transparency"
chmod +x "$t/bin"/*
export PATH="$t/bin:$OMARCHY_PATH/bin:$PATH"
fails=0
check() { local m="$1"; shift; if "$@"; then echo "ok    $m"; else echo "FAIL  $m"; fails=$((fails + 1)); fi; }
cur="$HOME/.local/state/omarchy/current"
bg() { basename "$(readlink "$cur/background")"; }
omarchy-theme-set nord 2>/dev/null
snapshot() { (cd "$HOME" && find . -type f ! -path './.local/state/omarchy/*' ! -path './.cache/*' | sort); }
mkdir -p "$HOME/.config/lazygit"; : >"$HOME/.config/lazygit/config.yml"   # the way Omarchy installs it
clean=$(snapshot)

"$repo/install.sh" --theme-only >"$t/log" 2>&1 || cat "$t/log"
check "--theme-only applies with the native loop" test "$(cat "$cur/theme.name") $(bg)" = "cosmos 1-magnetar.webp"
check "--theme-only installs neither service nor engine" test ! -e "$HOME/.local/bin/cosmos-engine" -a ! -e "$HOME/.config/systemd/user/cosmos-wallpaper.service"
"$repo/uninstall.sh" >/dev/null 2>&1
check "uninstall goes back to the previous theme" test "$(cat "$cur/theme.name")" = nord

"$repo/install.sh" >"$t/log" 2>&1 || cat "$t/log"
check "full install opens on the live engine" test "$(cat "$cur/theme.name") $(bg)" = "cosmos 1-magnetar-live.webp"
check "lazygit with the theme's colors" grep -q '#00D9FF' "$HOME/.config/lazygit/config.yml"
omarchy-hook theme-set nord; check "hook: another theme restores lazygit" test ! -s "$HOME/.config/lazygit/config.yml"
omarchy-hook theme-set cosmos; check "hook: Cosmos applies again" grep -q '#00D9FF' "$HOME/.config/lazygit/config.yml"
check "binaries installed" test -x "$HOME/.local/bin/cosmos" -a -x "$HOME/.local/bin/cosmos-engine"
check "service enabled" grep -q 'enable -q cosmos-wallpaper.service' "$t/systemctl"
"$HOME/.local/bin/cosmos" set rotation_period 180
"$HOME/.local/bin/cosmos" quality eco
"$HOME/.local/bin/cosmos" opacity 0.8
c="$HOME/.config/cosmos/cosmos.conf"
check "cosmos set uncomments and keeps the comment" grep -qE '^rotation_period = 180 +# 90 to 180$' "$c"
check "cosmos quality" grep -qE '^quality = eco +#' "$c"
check "cosmos opacity sets both" grep -qzE 'window_opacity = 0.8 .*window_opacity_inactive = 0.74 ' "$c"
printf 'quality = eco\n' >"$c"; "$HOME/.local/bin/cosmos" opacity 0.7
check "config from an older version accepts the new keys" grep -qx 'window_opacity = 0.7' "$c"
check "absurd opacity is rejected" bash -c "! '$HOME/.local/bin/cosmos' opacity 0.1 2>/dev/null"
"$HOME/.local/bin/cosmos" text; check "background with just the omarchy text" test "$(bg)" = 5-omarchy.webp
"$HOME/.local/bin/cosmos" helix; check "Helix scene" test "$(bg)" = 3-helix-live.webp
"$HOME/.local/bin/cosmos" magnetar
check "with the engine no video plays twice" test ! -e "$cur/theme/backgrounds/loops"
check "unknown key is rejected" bash -c "! '$HOME/.local/bin/cosmos' set does_not_exist 1 2>/dev/null"
"$repo/install.sh" >"$t/log" 2>&1 || cat "$t/log"
check "reinstalling keeps the config and the background" test "$(grep -c '^quality = eco' "$c") $(bg)" = "1 1-magnetar-live.webp"
omarchy-theme-set vantablack 2>/dev/null; omarchy-theme-set cosmos 2>/dev/null
check "going to another theme and back reopens the engine" test "$(bg)" = 1-magnetar-live.webp
"$HOME/.local/share/cosmos/uninstall.sh" >/dev/null 2>&1
check "uninstall goes back to the theme from before" test "$(cat "$cur/theme.name")" = nord
# Coming from Magnetar, the theme's old name: test/install.sh OMARCHY MAGNETAR_FOLDER
if [[ -n ${2:-} ]]; then
  omarchy-theme-set nord 2>/dev/null
  "$2/install.sh" >"$t/log" 2>&1 || cat "$t/log"
  "$HOME/.local/bin/magnetar" opacity 0.77; "$HOME/.local/bin/magnetar" helix
  "$repo/install.sh" >"$t/log" 2>&1 || cat "$t/log"
  check "migration: theme and scene kept" test "$(cat "$cur/theme.name") $(bg)" = "cosmos 3-helix-live.webp"
  check "migration: config kept" grep -q '^window_opacity = 0.77' "$c"
  check "migration: lazygit with the colors, only once" test "$(grep -c 'start (removed' "$HOME/.config/lazygit/config.yml")" = 1
  check "migration: nothing of the old name left" test -z "$(find "$HOME" -name '*magnetar*' ! -name '1-magnetar*' ! -name 'magnetar-*.webp')"
  "$HOME/.local/share/cosmos/uninstall.sh" >/dev/null 2>&1
  check "migration: uninstall goes back to the theme from before" test "$(cat "$cur/theme.name")" = nord
fi
check "no file left behind" test "$(snapshot)" = "$clean"
((fails == 0)) && echo "all good" || echo "$fails failure(s)"
exit $((fails > 0))
