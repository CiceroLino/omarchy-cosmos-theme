// Layered photo: light and stars stay, the gas texture moves. DISC: orbits. Otherwise: flows out from the center.
out vec4 o;
uniform sampler2D uGas, uStars, uFlow, uDetail;
uniform vec2 uRes, uScale;
uniform vec4 uRegion;            // only this is redrawn: outside it, nothing may depend on time
uniform float uTime, uFade, uBright, uMotion, uTwinkle;
vec2 detail(vec2 p, float lod) { return (textureLod(uDetail, p, lod).rg * 255. - 128.) / 42.; }
void main() {
  vec2 q = gl_FragCoord.xy / uRes - .5;
  vec2 uv = vec2(q.x, -q.y) * uScale + .5;
  vec4 f = texture(uFlow, uv);
  vec2 p = (uv - .5) * vec2(2560., 1440.);        // pixels of the prepared photo
  vec2 px = uScale * vec2(2560., 1440.) / uRes;   // how far one screen pixel goes
  float lap = uTime / 20.;
#ifdef DISC
  const float C = .995227, S = .097583;           // 5.6 degree tilt
  const vec2 AB = vec2(639.87, 65.095);           // disc semi-axes
  vec2 d = vec2(p.x * C + p.y * S, p.y * C - p.x * S) / AB;
  vec2 amount = max(f.rg * 255. - 128., 0.) / 254. * uMotion;
  vec3 g = texture(uGas, uv).rgb;
  float move = 0., z = px.y;
  // Only compute where there is something to move: most of the region is halo and sky.
  if (amount.x > .003) {
    // Dust lane: a ring with thickness, a quarter turn every 20 s.
    float x = clamp(d.x / .97, -.985, .985), y = sqrt(1. - x * x);
    move = amount.x * detail(vec2(acos(x) / TAU * 4. - .5 - lap, d.y - .97 * y + .5), log2(max(z * 1.05 / y, 1.))).g;
  }
  if (amount.y > .003) {
    // Arms: inner gas rotates faster, in wide rigid rings.
    float r = max(length(d), .05), a = atan(d.y, d.x) / TAU * 4.;
    float k = clamp(1. / r, 1., 3.), n = floor(k), w = smoothstep(.35, .65, k - n), l = log2(max(z * 1.97 / r, 1.));
    float arms = w < 1. ? detail(vec2(a - n * lap, r), l).r * (1. - w) : 0.;
    if (w > 0.) arms += detail(vec2(a - (n + 1.) * lap + .37, r), l).r * w;
    move += amount.y * arms;
  }
  if (move != 0.) g *= exp(move * vec3(.85, 1., 1.15));
#else
  vec3 g = vec3(0.);
  if (f.b > .004) {
    // The photo itself flows a little, in two copies that take turns every 10 s.
    vec2 d = (f.rg * 255. - 128.) / 127. * .014 * uMotion * vec2(.5625, 1.);
    float a = fract(lap * 2. + f.a), b = fract(a + .5), w = 1. - abs(2. * a - 1.);
    g = textureLod(uGas, uv - d * (a - .5), 0.).rgb * w + textureLod(uGas, uv - d * (b - .5), 0.).rgb * (1. - w);
    // Filaments running out from the center, at two speeds; and light fronts crossing the gas.
    float r = max(length(p), 1.), amount = .125 * uMotion * f.b * smoothstep(60., 260., r), t = 0.;
    if (amount > .003) {
      float th = atan(p.y, p.x) / TAU + (f.a - .5) * .012, s1 = r / 384. + (f.a - .5) * .08, l = log2(max(px.y * 326. / r, 1.));
      t = detail(vec2(th, s1 - lap), l).r + .7 * detail(vec2(th + .31, s1 * .75 - 2. * lap), l).r;
    }
    g *= exp(t * amount) * (1. + .13 * uMotion * f.b * sin(TAU * (lap * 3. - r / 560. + f.a * 1.2)));
  }
#endif
  vec3 s = texture(uStars, uv).rgb;
  vec2 e = min(gl_FragCoord.xy - uRegion.xy, uRegion.xy + uRegion.zw - gl_FragCoord.xy) / (uRes.y * .06);
  if (uRegion.x < 1.) e.x = 1.;
  if (uRegion.y < 1.) e.y = 1.;
  float in_ = clamp(min(e.x, e.y), 0., 1.);
  s *= 1. + in_ * uTwinkle * sin(TAU * (uTime * .15 + f.a * 37.)) * sin(TAU * (uTime * .1 + f.a * 61.));
  vec3 c = (g + s * (1. - .6 * min(g, 1.))) * uBright;
  c += (hash12(gl_FragCoord.xy) - .5) / 255. * step(.004, max(c.r, max(c.g, c.b)));
  o = vec4(clamp(c, 0., 1.) * uFade, uFade);
}
