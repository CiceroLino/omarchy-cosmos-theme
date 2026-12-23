#!/bin/bash
# Removes Cosmos completely. --keep-config keeps ~/.config/cosmos.
set -euo pipefail
keep=false
[[ ${1:-} != "--keep-config" ]] || keep=true
say() { printf '\e[36m::\e[0m %s\n' "$*"; }
state="$HOME/.local/state/omarchy"
data="$HOME/.local/share/cosmos"

if [[ -x $data/apps/cosmos-apps ]]; then "$data/apps/cosmos-apps" off; fi
rm -f "$HOME/.config/omarchy/hooks/theme-set.d/50-cosmos-apps"
if [[ $(cat "$state/current/theme.name" 2>/dev/null) == "cosmos" ]]; then
  back=$(cat "$data/previous-theme" 2>/dev/null || true)
  if [[ -z $back || ! -d ${OMARCHY_PATH:-/usr/share/omarchy}/themes/$back && ! -d $HOME/.config/omarchy/themes/$back ]]; then back=vantablack; fi
  say "switching back to theme $back"
  omarchy-theme-set "$back"
fi
if [[ -f $HOME/.config/systemd/user/cosmos-wallpaper.service ]]; then
  systemctl --user disable -q --now cosmos-wallpaper.service || true
  rm -f "$HOME/.config/systemd/user/cosmos-wallpaper.service"
  systemctl --user daemon-reload
fi
rm -f "$HOME/.local/bin/cosmos" "$HOME/.local/bin/cosmos-engine" "$state/theme-backgrounds/cosmos"
dest="$HOME/.config/omarchy/themes/cosmos"
if [[ -L $dest ]]; then rm -f "$dest"
elif [[ -f $dest/.cosmos || -f $dest/engine/cosmos ]]; then rm -rf "$dest"; fi
$keep || rm -rf "${XDG_CONFIG_HOME:-$HOME/.config}/cosmos"
rm -rf "$data"
say "Cosmos removed"
