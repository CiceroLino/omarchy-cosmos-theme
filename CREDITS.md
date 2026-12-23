# Credits

## Magnetar (`magnetar` scene)

**Reference image:** *Artist's impression of the magnetar in the star cluster Westerlund 1*, credit **ESO/L. Calçada**.
https://www.eso.org/public/images/eso1415a

ESO publishes its images under [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/),
with visible credit and unaltered credit text: https://www.eso.org/public/outreach/copyright/

**What was modified:** the original is not in this repository and was not altered
(sha256 `3838c71d995360e62a8647e773fd607f620662be8042e1e9bc1a50ba191838e8`). The sky's stars were detected in it
(position, brightness and color) and the region was extended with the same range of colors. The magnetar, the
corona and the field were rebuilt in a shader, guided by the original composition.
ESO does not endorse this project.

## Helix (`helix` scene)

*A new view of the Helix Nebula* (opo0432d). Credit: **NASA, ESA, C.R. O'Dell (Vanderbilt University), and M. Meixner,
P. McCullough, and G. Bacon (Space Telescope Science Institute)**. https://esahubble.org/images/opo0432d/

## Sombrero (`sombrero` scene)

*Sombrero Galaxy* (heic2506a). Credit: **ESA/Hubble & NASA, K. Noll**. https://esahubble.org/images/heic2506a/

Both photos are CC BY 4.0 (https://esahubble.org/copyright/). **Modifications:** gas and stars separated into layers,
sky extended to 16:9 with stars from the photo itself, background darkened and artistic motion added
(`tools/bake-photo.py`). ESA and NASA do not endorse this project.

## Black hole (`blackhole` scene)

Computed in this project, with no source image. The background stars come from the catalog derived from the ESO image.

## Licenses

`backgrounds/`, `scenes/`, `docs/*.jpg`, `docs/*.mp4`, `preview.png` and `engine/src/stars.bin` are derivative works
and are licensed CC BY 4.0. If you redistribute them, keep the credits above.

**Wayland protocols** in `engine/protocols/`: MIT license or equivalent, in each file's header.

**Omarchy** and the **Vantablack** theme: https://github.com/basecamp/omarchy
