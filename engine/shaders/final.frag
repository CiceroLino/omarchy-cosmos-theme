// Compositing: sky + corona + star + field, exposure and dither.
in vec2 vUv;
out vec4 o;
uniform sampler2D uSky, uField;
uniform vec2 uRes;
uniform mat3 uBody, uSpinA, uSpinB;    // camera → body (transposed on the CPU)
uniform float uTA, uTB, uMix, uPlasmaT;          // two plasma instants, blended to close the cycle
uniform float uFocal, uDist, uPulse, uHalo, uHaloGain, uFade, uExposure, uDetail;
uniform vec3 uPole;
uniform vec4 uWave;                    // radius, amplitude, width, azimuth

vec2 cells(vec3 p) {                   // granulation: distance to the two nearest cells
  vec3 i = floor(p), f = fract(p);
  float a = 8., b = 8.;
  for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
    vec3 g = vec3(float(x), float(y), float(z));
    vec3 d = g + hash33(i + g) - f;
    float e = dot(d, d);
    if (e < a) { b = a; a = e; } else if (e < b) b = e;
  }
  return sqrt(vec2(a, b));
}

// Plasma temperature at a point on the crust: 0 = deep blue, 1 = white.
float plasma(vec3 q, float t) {
  float s = t / uPlasmaT;
  vec3 w = vec3(vnoise(q * 3.1 + vec3(0., s, 3.)), vnoise(q * 3.1 + vec3(7., -s, 1.)), vnoise(q * 3.1 + vec3(s, 5., 9.))) - .5;
  vec3 k = q + w * .16;
  float big = fbm(k * 1.9 + vec3(0., 0., s * .55), 3);
  vec2 c = cells(k * 9.5 + vec3(s * .55, 0., -s * .35));
  float gran = smoothstep(.0, .38, c.y - c.x) - .55 * c.x;   // bright granules with cool edges
  float mott = fbm(k * 6.5 + vec3(s * .5, 0., 3.), 3);
  float fine = fbm(k * 21. + vec3(0., s * 1.4, 0.), uDetail > .5 ? 4 : 3);
  float fil = 1. - abs(2. * fbm(k * 4.6 + vec3(s * .8, 2., 0.), 4) - 1.);
  fil = smoothstep(.84, .99, fil);                        // hot filaments
  float vein = 1. - abs(2. * fbm(k * 6.2 + 40. - s * .3, 5) - 1.);
  vein = smoothstep(.93, 1., vein);                       // cool cracks in the crust
  float h = .69 + .46 * (big - .5) + .50 * (mott - .5) + .085 * (gran - .35) + .52 * (fine - .5) + .12 * fil - .15 * vein;
  return h;
}

void main() {
  vec2 px = (vUv - .5) * uRes;
  vec2 q = px / uRes.y;
  vec3 col = texelFetch(uSky, ivec2(gl_FragCoord.xy), 0).rgb;

  vec3 rd = normalize(vec3(q / uFocal, -1.));
  vec3 cam = vec3(0., 0., uDist);
  float b = -dot(cam, rd);
  float imp = sqrt(max(dot(cam, cam) - b * b, 0.));
  float pxR = uFocal / uDist * uRes.y;                    // pixels per radius
  float disc = 1. - smoothstep(-.7, .7, (imp - 1.) * pxR);

  // Corona and halo.
  if (imp > .95 && imp < 7.8) {
    float x = max(imp - 1., 0.);
    vec3 dir = normalize(vec3(q, 0.) + 1e-5);
    vec3 bd = uBody * dir;                                // direction in the body frame
    float lat = abs(bd.y);
    float n = x < 3. ? fbm(vec3(dir.xy * 2.4, uTA * .035 + x * .5), 3) : .5;   // far away, nobody sees the noise
    if (x > 2.) n = mix(n, .5, min(x - 2., 1.));
    if (uMix > 0. && x < 3.) n = mix(n, fbm(vec3(dir.xy * 2.4, uTB * .035 + x * .5), 3), uMix);
    float ext = uHalo * (1. + .22 * (n - .5) + .05 * lat);
    float e = x / ext;
    float fine = .82 + .36 * n;
    vec3 halo = PLASMA * (1.05 * exp(-e * 11.) * fine + .28 * exp(-e * 4.2))
              + ELECTRIC_BLUE * .34 * exp(-e * 2.1) * fine
              + MAGNETIC_BLUE * (.082 * exp(-e * 1.25) + .005 * exp(-e * .55));
    halo *= smoothstep(6.8, 2.5, x);
    // Poles: short flare at the base of the tufts.
    float cap = bd.y > 0. ? uPole.x : uPole.y;
    halo += CORE * (1.0 + .9 * cap) * smoothstep(.875, 1., lat) * exp(-x * 13.);
    if (uWave.y > 0.) {                                   // luminous wave that dissipates
      float ring = exp(-pow((imp - uWave.x) / uWave.z, 2.));
      float a = .55 + .45 * cos(atan(q.y, q.x) - uWave.w);
      halo += mix(PLASMA, ELECTRIC_BLUE, clamp(x * .5, 0., 1.)) * ring * uWave.y * a * (.7 + .6 * n);
    }
    // Slight extinction of the sky behind the corona keeps stars from looking "stuck" to the limb.
    col = col * (1. - .55 * exp(-x * 2.5)) + halo * uPulse * uHaloGain;
  }

  if (disc > 0.) {
    float inside = max(1. - imp * imp, 0.);
    vec3 pos = cam + rd * (b - sqrt(inside));
    vec3 nrm = normalize(pos);
    float mu = clamp(sqrt(inside), 0., 1.);
    float h = plasma(uSpinA * nrm, uTA);
    if (uMix > 0.) {
      float h2 = plasma(uSpinB * nrm, uTB);
      float m = uMix, norm = sqrt(m * m + (1. - m) * (1. - m));
      h = .69 + ((h - .69) * (1. - m) + (h2 - .69) * m) / norm;   // preserves contrast
    }
    vec3 bn = uBody * nrm;
    float capN = smoothstep(.80, 1.0, bn.y), capS = smoothstep(.80, 1.0, -bn.y);
    h += capN * (.42 + .30 * uPole.x) + capS * (.42 + .30 * uPole.y);
    h = h * mix(.66, 1.05, pow(mu, .60)) + .015;          // limb darkening
    h *= 1. + .55 * (uPulse - 1.);
    vec3 c = mix(vec3(.000, .050, .300), vec3(.000, .270, .860), smoothstep(.02, .34, h));
    c = mix(c, vec3(.045, .640, 1.05), smoothstep(.26, .56, h));
    c = mix(c, vec3(.480, .960, 1.12), smoothstep(.50, .80, h));
    c = mix(c, vec3(1.25, 1.42, 1.50), smoothstep(.74, 1.18, h));
    c = mix(vec3(.02, .60, 1.02) * (.75 + .5 * h), c, smoothstep(.0, .42, mu));   // cyan rim
    c += PLASMA * .25 * pow(1. - mu, 3.);
    if (uWave.y > 0.) {                                   // the wave starts by sweeping the crust
      float ang = acos(clamp(bn.y * (uWave.w > 0. ? 1. : -1.), -1., 1.)) / 3.14159;
      c += STELLAR * .5 * uWave.y * exp(-pow((ang - (uWave.x - .6)) * 9., 2.));
    }
    col = mix(col, c * 1.18 * uPulse, disc);
  }

  col += texelFetch(uField, ivec2(gl_FragCoord.xy), 0).rgb;

  // Soft shoulder that preserves hue: nothing blows out to flat white.
  col *= uExposure;
  float m = max(col.r, max(col.g, col.b));
  float s = m < .6 ? m : .6 + .4 * (1. - exp(-(m - .6) / .4 * .8));
  vec3 tint = col * (s / max(m, 1e-5));
  col = mix(tint, vec3(s), .32 * smoothstep(1.2, 3.5, m));
  col = mix(12.92 * col, 1.055 * pow(max(col, 0.), vec3(1. / 2.4)) - .055, step(.0031308, col));
  // Fixed triangular dither: no banding in the deep blues and no hiss.
  float r1 = hash12(gl_FragCoord.xy), r2 = hash12(gl_FragCoord.xy + 57.3);
  col += (r1 + r2 - 1.) / 255. * step(.0015, max(col.r, max(col.g, col.b)));
  o = vec4(clamp(col, 0., 1.) * uFade, uFade);
}
