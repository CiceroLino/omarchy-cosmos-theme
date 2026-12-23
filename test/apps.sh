#!/bin/bash
# Enters and leaves Cosmos over configs in several formats: on leaving, each file is restored byte for byte.
set -uo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
export HOME="$t" XDG_CONFIG_HOME="$t/c" XDG_STATE_HOME="$t/s"
unset HYPRLAND_INSTANCE_SIGNATURE
fails=0
check() { local m="$1"; shift; if "$@"; then echo "ok    $m"; else echo "FAIL  $m"; fails=$((fails + 1)); fi; }
hook() { bash "$repo/apps/cosmos-apps" hook "$1"; }
yaml() { python3 -c 'import sys, yaml; d = yaml.safe_load(open(sys.argv[1])) or {}; print(eval(sys.argv[2], {"d": d}))' "$1" "$2" 2>&1; }
lg="$t/c/lazygit/config.yml" ht="$t/c/htop/htoprc" cl="$t/c/cliamp/config.toml"
mkdir -p "$t"/c/{lazygit,lazydocker,htop,cliamp}

case_yaml() {  # case_yaml <description> <content> <expression> <expected>
  printf '%b' "$2" >"$lg"; cp "$lg" "$t/before"
  hook cosmos; hook cosmos          # twice: must not duplicate
  check "$1: applies" test "$(yaml "$lg" "$3")" = "$4"
  hook nord
  check "$1: restored byte for byte" cmp -s "$lg" "$t/before"
}
plasma='d["gui"]["theme"]["activeBorderColor"][0]'
case_yaml "empty, as Omarchy installs it" '' "$plasma" '#00D9FF'
case_yaml "no gui" 'git:\n  autoFetch: false\n' "(d['git']['autoFetch'], $plasma)" "(False, '#00D9FF')"
case_yaml "gui indented by 4" 'gui:\n    # note\n    nerdFontsVersion: "3"\ngit: {}\n' "(d['gui']['nerdFontsVersion'], $plasma)" "('3', '#00D9FF')"
case_yaml "own author colors" "gui:\n  authorColors:\n    Ana: red\n" "(d['gui']['authorColors'], $plasma)" "({'Ana': 'red'}, '#00D9FF')"
case_yaml "own theme is respected" "gui:\n  theme:\n    activeBorderColor: [red]\n" "$plasma" red
case_yaml "single-line gui is respected" 'gui: {border: single}\n' "d['gui']" "{'border': 'single'}"

rm "$lg"; ln -s "$t/dotfiles.yml" "$lg"; echo 'git: {}' >"$t/dotfiles.yml"
hook cosmos; check "dotfiles symlink stays a symlink" test -L "$lg"; hook nord
rm "$lg"; hook cosmos; check "missing file is created" test -s "$lg"
hook nord; check "and removed on leaving" test ! -e "$lg"
printf 'git: {}\ngui:\n  # cosmos: início (removido ao trocar de tema)\n  theme: {}\n  # cosmos: fim\n' >"$lg"
hook nord; check "block from an earlier version (Portuguese markers) is removed" test "$(cat "$lg")" = $'git: {}\ngui:'

for c in 'welcome_track = "x"\n' '# c\ntheme = "nord" # mine\nspeed = 1\n[ui]\ntheme = "n"\n' ''; do
  printf '%b' "$c" >"$cl"; cp "$cl" "$t/before"
  hook cosmos; n=$(awk '/^\[/ { exit } /^theme = "cosmos"$/' "$cl" | wc -l); hook cosmos
  check "cliamp: active theme before the sections" test "$n" = 1
  hook nord; check "cliamp: restored byte for byte" cmp -s "$cl" "$t/before"
done
hook cosmos; sed -i 's/"cosmos"/"winamp"/' "$cl"; hook nord
check "cliamp: theme you changed during Cosmos is kept" grep -q '^theme = "winamp"' "$cl"

printf 'fields=0 48\ncolor_scheme=3\ntree_view=1\n' >"$ht"; cp "$ht" "$t/before"
hook cosmos; check "htop: scheme applied" grep -qx 'color_scheme=6' "$ht"
hook nord; check "htop: restored byte for byte" cmp -s "$ht" "$t/before"
find "$t/c" -type f -exec sha256sum {} + | sort >"$t/a"; hook gruvbox; find "$t/c" -type f -exec sha256sum {} + | sort >"$t/b"
check "switching between other themes touches nothing" cmp -s "$t/a" "$t/b"
((fails == 0)) && echo "all good" || echo "$fails failure(s)"
exit $((fails > 0))
