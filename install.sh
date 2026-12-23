#!/bin/bash
# Installs the Cosmos theme and, when possible, the live engine. Never calls sudo on its own
# and never touches Omarchy or Vantablack files.
#   --theme-only   theme only (native loop, nothing is compiled)
#   --no-apply     install without switching the current theme
set -euo pipefail
src=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
themes="$HOME/.config/omarchy/themes"
dest="$themes/cosmos"
data="$HOME/.local/share/cosmos"
engine=true apply=true
for a in "$@"; do
  case $a in
    --theme-only) engine=false ;;
    --no-apply) apply=false ;;
    -h | --help) sed -n '2,5p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done
say() { printf '\e[36m::\e[0m %s\n' "$*"; }
die() { printf '\e[31merror:\e[0m %s\n' "$*" >&2; exit 1; }

((EUID != 0)) || die "run as your own user, without sudo"
command -v omarchy-theme-set >/dev/null || die "Omarchy not found (omarchy-theme-set is missing)"
version=$(omarchy-version 2>/dev/null || true)
base="${OMARCHY_PATH:-/usr/share/omarchy}"
say "Omarchy ${version:-(unknown version)} at $base"
[[ -f $base/themes/vantablack/colors.toml ]] || say "warning: Vantablack not found in $base; Cosmos is self-contained and carries on"
[[ -d $HOME/.local/state/omarchy/current ]] ||
  die "this theme is made for Omarchy 4 (native loops since 4.6). Update with: omarchy update"
command -v owe >/dev/null || say "warning: without OWE the native loop does not play; the still image stays"

# ---- theme ----
if [[ $src == "$(readlink -f "$dest" 2>/dev/null)" ]]; then
  say "theme is already at $dest"
  if [[ -d $dest/.git ]]; then
    say "warning: Omarchy ignores .lua files in cloned themes. For Cosmos window transparency and Neovim colors,"
    say "clone into another folder and run install.sh from there"
  fi
else
  if [[ -e $dest || -L $dest ]]; then
    [[ -f $dest/.cosmos || -f $dest/engine/cosmos ]] || die "$dest exists and is not from this project; move it first"
    rm -rf "$dest"
  fi
  mkdir -p "$dest"
  cp -r "$src"/{colors.toml,shell.controls.toml,hyprland.lua,neovim.lua,backgrounds,preview.png,LICENSE,CREDITS.md} "$dest/"
  touch "$dest/.cosmos"
  say "theme installed at $dest"
fi

# ---- apps Omarchy does not cover ----
mkdir -p "$data/apps" "$HOME/.config/omarchy/hooks/theme-set.d"
cp "$src"/apps/* "$data/apps/"
cp "$src/uninstall.sh" "$data/"
printf '%s\n' '#!/bin/bash' '# Cosmos: lazygit, lazydocker, cliamp, htop and fzf colors' \
  "exec \"\$HOME/.local/share/cosmos/apps/cosmos-apps\" hook \"\$1\"" >"$HOME/.config/omarchy/hooks/theme-set.d/50-cosmos-apps"
cfg="${XDG_CONFIG_HOME:-$HOME/.config}/cosmos"
mkdir -p "$cfg"
fresh=false
[[ -f $cfg/cosmos.conf ]] || fresh=true
! $fresh || cp "$src/config/cosmos.conf" "$cfg/"
cp "$src/config/cosmos.conf" "$data/cosmos.conf.default"
install -Dm755 "$src/engine/cosmos" "$HOME/.local/bin/cosmos"

# ---- engine ----
if $engine; then
  missing=()
  for c in gcc make pkg-config wayland-scanner; do command -v "$c" >/dev/null || missing+=("$c"); done
  if ((${#missing[@]} == 0)); then
    pkg-config --exists wayland-client wayland-egl egl glesv2 libwebp || missing+=("wayland/libglvnd/libwebp")
  fi
  if ((${#missing[@]})); then
    say "live engine not built, missing: ${missing[*]}"
    say "install with: omarchy pkg add gcc make pkgconf wayland libglvnd libwebp   and run again"
    engine=false
  else
    say "building the engine"
    build=$(mktemp -d)
    trap 'rm -rf "$build"' EXIT
    make -s -C "$src/engine" BUILD="$build" PREFIX="$HOME/.local" install
    install -Dm644 "$src/systemd/cosmos-wallpaper.service" "$HOME/.config/systemd/user/cosmos-wallpaper.service"
    systemctl --user daemon-reload
    systemctl --user enable -q cosmos-wallpaper.service
    systemctl --user restart cosmos-wallpaper.service
    mkdir -p "$data/scenes"
    cp "$src"/scenes/*.webp "$data/scenes/"
    # With the engine, each scene is a "-live" background and the videos go away: nothing runs twice.
    if [[ -f $dest/.cosmos ]]; then
      rm -rf "$dest/backgrounds/loops"
      for f in "$dest"/backgrounds/[1-4]-*.webp; do [[ $f == *-live.webp ]] || mv "$f" "${f%.webp}-live.webp"; done
    fi
    say "engine running as a user service"
    [[ :$PATH: == *":$HOME/.local/bin:"* ]] || say "warning: ~/.local/bin is not in this session's PATH"
  fi
fi

# ---- apply ----
# This theme used to be called Magnetar: carry over the config and the current scene, and remove the old one.
scene=1-magnetar-live.webp
if $apply && [[ -x $HOME/.local/share/magnetar/uninstall.sh ]]; then
  say "migrating from the Magnetar theme"
  old="${XDG_CONFIG_HOME:-$HOME/.config}/magnetar/magnetar.conf"
  if $fresh && [[ -f $old ]]; then sed 's/magnetar \(opacity\|set\|quality\|event\)/cosmos \1/' "$old" >"$cfg/cosmos.conf"; fi
  shown=$(readlink "$HOME/.local/state/omarchy/current/background" 2>/dev/null || true)
  if [[ $(cat "$HOME/.local/state/omarchy/current/theme.name" 2>/dev/null) == "magnetar" && -f $dest/backgrounds/${shown##*/} ]]; then scene=${shown##*/}; fi
  "$HOME/.local/share/magnetar/uninstall.sh" >/dev/null || die "could not remove the Magnetar theme; run ~/.local/share/magnetar/uninstall.sh and try again"
fi
if $apply; then
  current="$HOME/.local/state/omarchy/current/theme.name"
  previous=$(cat "$current" 2>/dev/null || true)
  shown=$(readlink "$HOME/.local/state/omarchy/current/background" 2>/dev/null || true)
  if [[ -n $previous && $previous != "cosmos" ]]; then mkdir -p "$data"; echo "$previous" >"$data/previous-theme"; fi
  if $engine; then
    # Omarchy's own per-theme background memory already opens on the live engine.
    mem="$HOME/.local/state/omarchy/theme-backgrounds"
    mkdir -p "$mem"
    [[ $previous == "cosmos" ]] || echo "$HOME/.local/state/omarchy/current/theme/backgrounds/$scene" >"$mem/cosmos"
  fi
  omarchy-theme-set cosmos
  # Re-applying the active theme makes Omarchy advance to the next background: go back to the one you had.
  if [[ $previous == "cosmos" && -f $shown ]]; then omarchy-theme-bg-set "$shown"
  elif [[ $previous == "cosmos" ]]; then "$HOME/.local/bin/cosmos" magnetar; fi
  "$data/apps/cosmos-apps" on
  say "Cosmos theme applied"
fi
if $engine; then say "done. See: cosmos status | cosmos measure"; else say "done (Omarchy native loop)"; fi
