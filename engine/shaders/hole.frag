// Frame by frame: up to 5 texture reads and no integration.
out vec4 o;
uniform highp sampler2D uHit, uLight;
uniform sampler2D uBase, uDisc, uGlow;
uniform vec2 uRes, uOrigin;
uniform float uTime, uFade, uBright, uPulse, uLinear;
const float R_IN = 3.0, R_OUT = 13.0;
vec3 heat(float t) {
  vec3 c = mix(vec3(.42, .045, .006), vec3(1.0, .30, .055), smoothstep(.22, .60, t));
  c = mix(c, vec3(1.0, .70, .36), smoothstep(.55, .88, t));
  return mix(c, vec3(1.0, .93, .82), smoothstep(.85, 1.15, t));
}
// The disc is 5 wide rings rotating rigidly, each at its own speed, with overlapping
// edges. The gas truly travels its orbit, without dissolving and reappearing.
const float TURNS[7] = float[7](3., 3., 2., 2., 1., 1., 1.);   // quarter turns every 20 s
float gas(vec2 h, float lod) {
  float v = clamp(log(h.y / R_IN) / log(R_OUT / R_IN), 0., .9999);
  float z = v * 5., i = floor(z), f = smoothstep(.15, .85, z - i);
  int k = int(i);
  float u = h.x * 4. / TAU, t = uTime / 20.;
  float a = textureLod(uDisc, vec2(u + TURNS[k] * t + i * .37, v), lod).r;
  float b = textureLod(uDisc, vec2(u + TURNS[k + 1] * t + (i + 1.) * .37, v), lod).r;
  return mix(a, b, f) * (1. + .5 * f * (1. - f));
}
void main() {
  ivec2 px = ivec2(gl_FragCoord.xy), q = px - ivec2(uOrigin);
  vec3 col = texelFetch(uBase, px, 0).rgb;
  if (all(greaterThanEqual(q, ivec2(0))) && all(lessThan(q, textureSize(uLight, 0)))) {
    vec4 L = texelFetch(uLight, q, 0);
    if (L.x + L.z > .0008) {
      vec4 H = texelFetch(uHit, q, 0);
      vec2 lod = floor(L.yw * .5) / 8.;
      L.yw = mod(L.yw, 2.);
      if (L.z > .0008) {
        float n = gas(H.zw, lod.y);
        col = col * (1. - .9 * clamp(L.z * (.2 + n), 0., 1.)) + heat(L.w) * L.z * (.05 + 1.5 * n * n) * uPulse;
      }
      if (L.x > .0008) {
        float n = gas(H.xy, lod.x);
        col = col * (1. - .94 * clamp(L.x * 2.2 * (.25 + n), 0., 1.)) + heat(L.y) * L.x * (.05 + 1.5 * n * n) * uPulse;
      }
    }
  }
  if (uLinear > .5) { o = vec4(col, 1.); return; }
  col += textureLod(uGlow, gl_FragCoord.xy / uRes, 0.).rgb * uPulse;
  col *= uBright;
  float m = max(col.r, max(col.g, col.b)), s = m < .55 ? m : .55 + .45 * (1. - exp(-(m - .55) / .45 * .75));
  col = mix(col * (s / max(m, 1e-5)), vec3(s), .28 * smoothstep(1., 3., m));
  col = mix(12.92 * col, 1.055 * pow(max(col, 0.), vec3(1. / 2.4)) - .055, step(.0031308, col));
  col += (hash12(gl_FragCoord.xy) + hash12(gl_FragCoord.xy + 57.3) - 1.) / 255. * step(.0015, max(col.r, max(col.g, col.b)));
  o = vec4(clamp(col, 0., 1.) * uFade, uFade);
}
