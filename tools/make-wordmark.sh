#!/bin/bash
# Wallpaper with just the "omarchy" text in the theme colors.
# Usage: tools/make-wordmark.sh [logo.svg]    (default: the installed Omarchy logo)   Requires: librsvg, imagemagick, libwebp
set -euo pipefail
cd "$(dirname "$0")/.."
logo=${1:-${OMARCHY_PATH:-/usr/share/omarchy}/logo.svg}
im=$(command -v magick || command -v convert)
color() { awk -F'"' -v k="$1" '$1 ~ "^" k " *=" { print $2 }' colors.toml; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
# The drawing is Omarchy's; only the color is ours: plasma at the top, electric-blue at the bottom.
rsvg-convert -w 1500 "$logo" -o "$tmp/l.png"
size=$("$im" "$tmp/l.png" -format '%wx%h' info:)
"$im" -size "$size" "gradient:$(color cyan)-$(color accent)" \( "$tmp/l.png" -alpha extract \) -alpha off -compose CopyOpacity -composite "$tmp/c.png"
"$im" -size 3840x2160 "xc:$(color background)" "$tmp/c.png" -gravity center -compose over -composite -depth 8 "$tmp/w.png"
cwebp -quiet -lossless "$tmp/w.png" -o backgrounds/5-omarchy.webp
