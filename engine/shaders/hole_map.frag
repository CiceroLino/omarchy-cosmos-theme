// Where each pixel sees the disc: angle and radius of the first two crossings,
// brightness, temperature and the right texture level of detail (avoids shimmering).
layout(location = 0) out vec4 oHit;
layout(location = 1) out vec4 oLight;
uniform vec2 uOrigin;
float lod(vec2 h, vec4 a, vec4 b) {     // neighbors in x and in y; each may have swapped order
  if (h.y < R_IN) return 0.;
  vec2 dx = abs(a.y - h.y) < abs(a.w - h.y) ? a.xy : a.zw, dy = abs(b.y - h.y) < abs(b.w - h.y) ? b.xy : b.zw;
  dx -= h; dy -= h;
  dx.x -= TAU * floor(dx.x / TAU + .5); dy.x -= TAU * floor(dy.x / TAU + .5);
  vec2 k = vec2(4. / TAU * 1024., 512. / (h.y * log(R_OUT / R_IN)));
  float A = length(dx * k), B = length(dy * k);
  return clamp(log2(max(max(A, B), 1.)) * .75 + log2(max(min(A, B), 1.)) * .25 - .35, 0., 6.);
}
void main() {
  vec2 p = gl_FragCoord.xy + uOrigin - .5 * uRes;
  Ray R = trace(p / uRes.y), X = trace((p + vec2(1., 0.)) / uRes.y), Y = trace((p + vec2(0., 1.)) / uRes.y);
  oHit = R.hit;
  oLight = R.light + 2. * vec4(0., floor(8. * lod(R.hit.xy, X.hit, Y.hit)), 0., floor(8. * lod(R.hit.zw, X.hit, Y.hit)));
}
