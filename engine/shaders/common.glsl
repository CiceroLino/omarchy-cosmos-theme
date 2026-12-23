// Cosmos: shared functions. Length unit = star radius.
precision highp float;
precision highp int;

const float TAU = 6.28318530718;
const vec3 MAGNETIC_BLUE = vec3(0.000, 0.108, 1.000);   // #005DFF, linear
const vec3 ELECTRIC_BLUE = vec3(0.000, 0.262, 1.000);   // #008CFF
const vec3 PLASMA        = vec3(0.000, 0.694, 1.000);   // #00D9FF
const vec3 STELLAR       = vec3(0.392, 0.863, 1.000);   // #A8EFFF
const vec3 CORE          = vec3(0.807, 0.956, 1.000);   // #E8FAFF

float hash11(float p) { p = fract(p * .1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash12(vec2 p) { vec3 q = fract(vec3(p.xyx) * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float hash13(vec3 p) { p = fract(p * .1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
vec3 hash33(vec3 p) { p = fract(p * vec3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return fract((p.xxy + p.yxx) * p.zyx); }

float vnoise(vec3 p) {
  vec3 i = floor(p), f = fract(p);
  f = f * f * f * (f * (f * 6. - 15.) + 10.);
  return mix(mix(mix(hash13(i), hash13(i + vec3(1,0,0)), f.x),
                 mix(hash13(i + vec3(0,1,0)), hash13(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(hash13(i + vec3(0,0,1)), hash13(i + vec3(1,0,1)), f.x),
                 mix(hash13(i + vec3(0,1,1)), hash13(i + vec3(1,1,1)), f.x), f.y), f.z);
}

const mat3 ROT = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float fbm(vec3 p, int oct) {
  float a = .5, s = 0., n = 0.;
  for (int i = 0; i < oct; i++) { s += a * vnoise(p); n += a; a *= .5; p = ROT * p * 2.03; }
  return s / n;
}
