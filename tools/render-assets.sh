#!/bin/bash
# Renders the static wallpapers and the native loop from the same shader as the engine.
# Usage: tools/render-assets.sh [stills|loop|all] [scene]
#    Requires: ffmpeg, imagemagick, libwebp
set -euo pipefail
cd "$(dirname "$0")/.."
engine=engine/build/cosmos-engine
[[ -x $engine ]] || make -C engine
unset COSMOS_CONFIG
what=${1:-all}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

still() {  # still <size> <instant> <output> <scene>
  "$engine" --frames 1 --size "$1" --time "$2" --scene "$4" >"$tmp/f.raw"
  convert -size "$1" -depth 8 "rgba:$tmp/f.raw" -alpha off "$tmp/f.png"
  case $3 in
    # Lossless: lossy compression wipes out the dither and brings banding into the blues.
    *.webp) cwebp -quiet -lossless -m 5 "$tmp/f.png" -o "$3" ;;
    *) cp "$tmp/f.png" "$3" ;;
  esac
}

# <order> <scene> <still size>. The photos have 1440p of real detail; more than that would only add weight.
scenes=("1 magnetar 3840x2160" "2 blackhole 3840x2160" "3 helix 2560x1440" "4 sombrero 2560x1440")

mkdir -p backgrounds/loops
for entry in "${scenes[@]}"; do
  read -r n scene size <<<"$entry"
  [[ -z ${2:-} || $2 == "$scene" ]] || continue
  if [[ $what != "loop" ]]; then still "$size" 0 "backgrounds/$n-$scene.webp" "$scene"; fi
  if [[ $what != "stills" ]]; then
    # Format required by Omarchy (docs/theming.md): H.264, one keyframe, no
    # B-frames, tagged colors, up to 20 s. The last frame joins the first.
    "$engine" --scene "$scene" --frames 600 --fps 30 --cycle 20 --size 1920x1080 |
      ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s 1920x1080 -r 30 -i - \
        -vf "scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd+full_chroma_int,format=yuv420p" \
        -c:v libx264 -preset slow -crf 18 -x264-params "keyint=600:min-keyint=600:scenecut=0:bframes=0:aq-mode=3:aq-strength=1.1:deblock=-1,-1" \
        -color_primaries bt709 -color_trc bt709 -colorspace bt709 -color_range tv \
        -movflags +faststart -an "backgrounds/loops/$n-$scene.mp4"
  fi
done
