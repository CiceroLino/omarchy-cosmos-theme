// Diffuse glow: sum of ever smaller versions of the image. Once per resolution.
in vec2 vUv;
out vec4 o;
uniform sampler2D uSrc;
void main() {
  vec3 c = vec3(0.);
  for (int l = 2; l < 7; l++) {
    vec2 t = exp2(float(l)) / vec2(textureSize(uSrc, 0));
    vec3 s = vec3(0.);
    for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
      float w = exp(-float(i * i + j * j) * .45);
      s += w * textureLod(uSrc, vUv + vec2(i, j) * t * .8, float(l)).rgb;
    }
    c += s / 7.0 * (l < 4 ? .040 : .036);
  }
  o = vec4(c, 1.);
}
