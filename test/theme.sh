#!/bin/bash
# Applies the theme with Omarchy's real scripts in a throwaway HOME and checks the result.
# Usage: test/theme.sh /path/to/omarchy     (default: $OMARCHY_PATH or /usr/share/omarchy)
set -uo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
export OMARCHY_PATH="${1:-${OMARCHY_PATH:-/usr/share/omarchy}}"
[[ -x $OMARCHY_PATH/bin/omarchy-theme-set ]] || { echo "Omarchy not found at $OMARCHY_PATH" >&2; exit 2; }
before=$(find "$OMARCHY_PATH/themes/vantablack" -type f -exec sha256sum {} + | sort | sha256sum)
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
export HOME="$t" XDG_RUNTIME_DIR="$t/run" OMARCHY_THEME_HEADLESS=1 PATH="$OMARCHY_PATH/bin:$PATH"
fails=0
check() { local m="$1"; shift; if "$@"; then echo "ok    $m"; else echo "FAIL  $m"; fails=$((fails + 1)); fi; }
cur="$HOME/.local/state/omarchy/current"
mkdir -p "$XDG_RUNTIME_DIR" "$HOME/.config/omarchy/themes/cosmos"
cp -r "$repo"/{colors.toml,shell.controls.toml,hyprland.lua,neovim.lua,backgrounds,preview.png} "$HOME/.config/omarchy/themes/cosmos/"
run() { omarchy-theme-set "$1" 2>"$t/err"; }

run vantablack; vanta=$(cd "$cur/theme" && find . -type f ! -path './backgrounds/*' ! -name '*.png' | sort)
run Cosmos; check "omarchy theme set Cosmos" test "$(cat "$cur/theme.name")" = cosmos
check "default background is the native loop's pair" test "$(basename "$(readlink "$cur/background")")" = 1-magnetar.webp
check "every loop has its pair" bash -c "cd '$cur/theme/backgrounds' && for f in loops/*.mp4; do b=\$(basename \$f .mp4); [[ -f \$b.webp ]] || exit 1; done"
mag=$(cd "$cur/theme" && find . -type f ! -path './backgrounds/*' ! -name '*.png' ! -name 'shell.controls.toml' | sort)
check "generates the same $(wc -l <<<"$mag") app files as Vantablack" test "$vanta" = "$mag"
check "no template marker left over" bash -c "! grep -rlE '\{\{' '$cur/theme' --exclude='*.png' --exclude-dir=backgrounds"
check "Neovim and Hyprland use the theme's files" bash -c "cmp -s '$repo/neovim.lua' '$cur/theme/neovim.lua' && cmp -s '$repo/hyprland.lua' '$cur/theme/hyprland.lua'"
lua=$(command -v lua5.4 || command -v lua || command -v luajit || true)
if [[ -n $lua ]]; then
  check "hyprland.lua loads with Omarchy's modules" env WANT_OPACITY="0.900 0.840" WANT_BLUR=true "$lua" "$repo/test/hyprland.lua" "$repo" "$OMARCHY_PATH"
fi
check "Hyprland border as a gradient" grep -q 'rgba(00d9ffee)", "rgba(005dffee)' "$cur/theme/hyprland.lua"
check "shell focus in plasma" grep -qE '^focus-border += "#00D9FF"' "$cur/theme/shell.toml"
check "a single [controls] section" test "$(grep -c '^\[controls\]' "$cur/theme/shell.toml")" = 1
git -C "$HOME/.config/omarchy/themes/cosmos" init -q
run cosmos; check "cloned from GitHub: without the .lua files, Omarchy generates equivalents" grep -q '#00D9FF' "$cur/theme/neovim.lua"
check "and the border is still the theme's" grep -q 'rgba(00d9ffee)", "rgba(005dffee)' "$cur/theme/hyprland.lua"
check "Vantablack untouched" test "$before" = "$(find "$OMARCHY_PATH/themes/vantablack" -type f -exec sha256sum {} + | sort | sha256sum)"
python3 - "$repo/colors.toml" <<'PY' || fails=$((fails + 1))
import sys, tomllib
c = tomllib.load(open(sys.argv[1], "rb"))
def lum(h):
    v = [int(h[i:i+2], 16) / 255 for i in (1, 3, 5)]
    v = [x / 12.92 if x <= .03928 else ((x + .055) / 1.055) ** 2.4 for x in v]
    return .2126 * v[0] + .7152 * v[1] + .0722 * v[2]
def ratio(a, b):
    a, b = sorted((lum(c[a]), lum(c[b])), reverse=True)
    return (a + .05) / (b + .05)
bad = 0
names = ["foreground", "light_foreground", "accent", "muted", "red", "yellow", "orange", "green", "cyan", "blue", "magenta"]
for n in names:
    r = ratio(n, "background"); bad += r < 4.5
    print(f"{'ok   ' if r >= 4.5 else 'FAIL '} contrast {n:<17}{r:5.1f}:1 on black")
r = ratio("bright_foreground", "selection"); bad += r < 4.5
print(f"{'ok   ' if r >= 4.5 else 'FAIL '} contrast selected text {r:5.1f}:1")
sys.exit(bad > 0)
PY
((fails == 0)) && echo "all good" || echo "$fails failure(s)"
exit $((fails > 0))
