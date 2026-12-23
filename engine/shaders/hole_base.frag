// What does not move: bent sky, shadow and photon ring, with antialiasing.
out vec4 o;
uniform sampler2D uSky;
uniform vec2 uOrigin;
void main() {
  vec3 sum = vec3(0.);
  for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
    vec2 px = gl_FragCoord.xy + (vec2(i, j) + .5) / 4. - .5;
    Ray R = trace((px - .5 * uRes) / uRes.y);
    vec3 c = R.rest;
    if (!R.fell && R.dir.z > .15) {
      vec2 uv = R.dir.xy / R.dir.z * FOCAL * vec2(uRes.y / uRes.x, 1.) + .5;
      uv = 1. - abs(1. - mod(uv, 2.));
      c += R.tr * textureLod(uSky, uv, 0.).rgb * .36;
    }
    sum += c / (1. + max(c.r, max(c.g, c.b)) * .5);
  }
  o = vec4(sum / 16., 1.);
}
