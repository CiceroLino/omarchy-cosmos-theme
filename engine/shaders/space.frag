// Void: black, with deep blue and dust at the edge of perception.
in vec2 vUv;
out vec4 o;
uniform vec2 uRes;
uniform float uDust;
void main() {
  vec2 p = (vUv - .5) * vec2(uRes.x / uRes.y, 1.);
  float r = length(p);
  vec3 q = vec3(p * 1.7, 3.1);
  float w = fbm(q * 1.3 + 9., 4);
  float d = fbm(q + vec3(w * 1.6, -w, w), 6);
  d = smoothstep(.46, .86, d);
  float lane = smoothstep(.40, .70, fbm(q * 2.1 + 21., 5));
  vec3 c = vec3(.00010, .00035, .00125) * (1.2 - .8 * smoothstep(.2, 1., r));
  c += uDust * d * mix(vec3(.0011, .0022, .0068), vec3(.0030, .0024, .0040), .35 * w) * (1. - .75 * lane);
  o = vec4(c, 1.);
}
