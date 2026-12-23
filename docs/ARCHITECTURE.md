# Architecture

## What Omarchy 4.6 offers

- A theme is a `colors.toml`; each app's files are generated from it. Vantablack is just that, plus the backgrounds.
- Video backgrounds are played by OWE. A still can have a loop of the same name in `backgrounds/loops/`, up to 20 s long.
- A theme cloned from Git cannot ship Lua, terminal configs or `vscode.json`. Cosmos ships `neovim.lua` and `hyprland.lua`;
  if they are dropped, Omarchy generates equivalents with the same colors, without the transparency setting.

## Why two animated wallpapers

| | Native loop | Live engine |
|---|---|---|
| 90 to 180 s rotation | the surface turns and blends | complete |
| Events every 45 to 180 s | do not fit in 20 s | yes, at random |
| Configurable | no | yes |
| Extra code | none | one binary and one user service |

A shader inside Omarchy's shell (Quickshell) was ruled out: a crash there would take down the bar and the menu.

## Engine

```
cosmos-engine --daemon      sleeps on inotify over the current background link (≈ 3 MB, no GPU)
 └─ cosmos-render --run     exists only while the chosen background ends in "-live"
```

- Switching themes stops the renderer and gives back all its memory. If it crashes, it comes back with increasing
  backoff, and Omarchy's 4K still is always underneath.
- One `wlr-layer-shell` surface per monitor, on the background layer, not capturing clicks, with fractional scaling.
- In Hyprland, on the same layer the last one in stays on top. If the shell restarts, the engine recreates its surface.
- Pacing: it only draws when the compositor asks for a frame and the FPS limit allows. GPU context at low priority.
- Hyprland state is read-only: fullscreen, coverage and lock (`solitaryBlockedBy: LOCK`, the same signal Omarchy uses).

### Precomputed scenes

- **Black hole**: the path of each light ray is integrated once per resolution (in slices, so the desktop does not
  freeze). It stores where on the disc each pixel lands; each frame only samples the gas texture at that point. The
  disc is wide rings rotating rigidly at different speeds, with overlapping edges.
- **Photos**: `tools/bake-photo.py` separates stars, gas light and gas texture (clumps and filaments), the latter in
  polar coordinates. The engine moves only the texture: in Sombrero it turns in orbit, in Helix it flows out from the
  center. The photo's light and colors stay in place, so nothing smears. Where there is no gas, none of this is computed.
- If the buffer handed back by the compositor still holds a full frame, only the animated region is redrawn and
  recomposited.

### Each magnetar frame

1. **Sky**: 16 thousand stars and dust, drawn once per resolution and stored in a texture.
2. **Field**: 24 lines traced point by point over the reference image (`engine/src/field_lines.h`), with assigned
   depth, drawn as 3D ribbons. Each fragment tests whether the camera ray crosses the sphere before reaching it, hence
   exact occlusion in front and behind. The arcs sway ±11° around the original pose instead of rotating with the
   crust, so they stay recognizable; `field_rotation = true` makes them rotate along.
3. **Compositing**: corona, surface (3D noise in body coordinates, so the rotation is real), hue-preserving exposure
   and dither, so there is no banding in the blues.

Everything periodic has its frequency adjusted to close on a 2 h cycle, and the plasma blends at the end of it. The
20 s loop is the same code with a 20 s cycle. Frame 0 of the engine, the loop and the still are identical, so the
start does not jump.

## Verification

| Test | Command | Covers |
|---|---|---|
| Unit | `make -C engine test` | IPC and configuration parsing |
| End to end | `test/integration.sh` | headless sway with simulated Hyprland IPC: pauses, FPS, crashes, monitors, battery |
| Apps | `test/apps.sh` | lazygit, lazydocker, cliamp and htop: applies and restores byte for byte |
| Theme | `test/theme.sh <omarchy>` | applies with Omarchy's real scripts; contrast; Vantablack untouched |
| Install | `test/install.sh <omarchy>` | installs, reinstalls, uninstalls, nothing left behind |

Measured with software rendering: over 120 s, the star varies 6.9% peak to peak and never more than 0.3% in 0.1 s. At
the loop seam, the difference between the last and the first rendered frame equals that of two neighboring frames.

**Not verified here:** a real GPU, the NVIDIA driver, real Hyprland (the window rules were loaded with Omarchy's Lua
modules, without a compositor), full LazyVim (the theme was opened in Neovim with aether, lazy.nvim and lualine) and
cliamp running (the theme file passed its validator).

## Rebuilding the images

```bash
python3 tools/extract_stars.py original.png engine/src/stars.bin   # numpy, opencv
tools/make-wordmark.sh                                             # librsvg
python3 tools/bake-photo.py helix photo.png scenes/                # same for sombrero
tools/render-assets.sh                                             # ffmpeg, imagemagick, libwebp
```
