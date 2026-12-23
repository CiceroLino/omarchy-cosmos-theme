// Field lines: arcs traced from the reference image, with depth, in perspective.
// Everything is 3D geometry: occlusion by the star is resolved in the fragment shader.
layout(location = 0) in vec4 aL;   // tuft: L and azimuth; open: pole in x; -, thickness
layout(location = 1) in vec4 aM;   // brightness, seed, kind (0 arc, 1 open, 2 tuft), arc index
layout(location = 2) in vec2 aS;   // strand: phase and distance to the main thread
uniform vec2 uRes;
uniform mat3 uBody;                // body → camera
uniform float uTime, uLoop, uFocal, uDist, uSegs, uOsc;
uniform vec4 uBoost;               // index, gain, pulse position, pulse amplitude
uniform vec3 uPole;                // N boost, S boost, stretch
uniform vec4 uEject;               // pole, progress, amplitude, azimuth
uniform vec2 uArc;                 // arc oscillation period, in s
out vec3 vPos;
out float vAcross, vHalf;
out float vS, vR;
flat out vec4 vLine;               // brightness, seed, kind, thickness px
flat out vec4 vEvt;                // gain, pulse pos., pulse amp., pole

float per(float lo, float hi, float k) {   // frequency that closes on the cycle period
  float f = 1. / mix(lo, hi, hash11(k));
  return max(1., floor(f * uLoop + .5)) / uLoop;
}
float osc(float lo, float hi, float k) { return sin(TAU * per(lo, hi, k) * uTime + TAU * hash11(k + 3.7)); }

uniform highp sampler2D uCurve;    // arcs traced from the reference, in the body frame
vec3 traced(float s, float row) {
  float x = clamp(s, 0., 1.) * float(textureSize(uCurve, 0).x - 1);
  int i = int(min(x, float(textureSize(uCurve, 0).x - 2))), r = int(row + .5);
  return mix(texelFetch(uCurve, ivec2(i, r), 0).xyz, texelFetch(uCurve, ivec2(i + 1, r), 0).xyz, x - float(i));
}

vec3 spin(vec3 p, float a) {       // around the magnetic axis
  float c = cos(a), s = sin(a);
  return vec3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
}

vec3 line(float s, float seed, float kind, float pole) {
  if (kind > 1.5) {                // polar tuft: just the start of a dipole line
    float L = aL.x, th = mix(asin(sqrt(1. / L)), asin(sqrt(min((1. + aM.w) / L, 1.))), s);
    if (pole > .5) th = 3.14159265 - th;
    float ph = aL.y + uOsc * s * .035 * osc(uArc.x, uArc.y, seed * 57. + 2.), st = sin(th);
    return L * st * st * vec3(st * cos(ph), cos(th), st * sin(ph));
  }
  vec3 p = traced(s, aM.w);
  // Pinned at the poles, loose in the middle: the arc breathes, it does not whip.
  float env = kind > .5 ? smoothstep(0., .5, s) : sin(clamp(s, 0., 1.) * 3.14159265);
  float o1 = osc(uArc.x, uArc.y, seed * 91.), o2 = osc(uArc.x, uArc.y, seed * 57. + 2.), o3 = osc(uArc.x, uArc.y * .75, seed * 23. + 5.);
  float k = uOsc * env * (.016 * o1 + .008 * sin(s * 9. + 6. * o2));
  float a = uOsc * env * (.030 * o2 + .012 * sin(s * 11. + 5. * o3 + seed * 40.));
  // Braided strands: the distance to the main thread goes back and forth along the arc.
  float tw = TAU * (s * mix(2.5, 5., hash11(seed * 13.)) + aS.x);
  k += env * aS.y * sin(tw);
  a += env * aS.y * .8 * cos(tw * .7);
  return spin(p * (1. + k), a);
}

vec2 proj(vec3 p) { return uFocal * p.xy / (uDist - p.z) * uRes.y; }

void main() {
  float s = floor(float(gl_VertexID) * .5) / uSegs;
  float side = float(gl_VertexID & 1) * 2. - 1.;
  float kind = aM.z, seed = aM.y;
  float pole = kind > 1.5 ? step(.5, fract(seed * 53.)) : 0.;
  float u = s;
  vec3 b = line(u, seed, kind, pole);
  float e = .006;
  vec3 bn = line(min(u + e, 1.), seed, kind, pole);
  vec3 bp = line(max(u - e, 0.), seed, kind, pole);
  vec3 p = uBody * b;
  vec2 a = proj(p), t = proj(uBody * bn) - proj(uBody * bp);
  float tl = length(t);
  vec2 n = tl > 1e-4 ? vec2(-t.y, t.x) / tl : vec2(1., 0.);
  float persp = uDist / (uDist - p.z);
  float h = uRes.y / 1080.;
  float core = max(aL.w * h * persp, .62);
  vHalf = core * (kind > 1.5 ? 4. : 6.5) + 1.;
  a += n * side * vHalf;
  vPos = p; vAcross = side * vHalf; vS = u; vR = length(b);
  float life = .72 + .28 * osc(uArc.x * 1.1, uArc.y, seed * 71. + 9.);
  // A line seen head-on collapses to a point: do not let brightness pile up.
  life *= smoothstep(.10, .45, tl / (length(bn - bp) * uFocal / uDist * uRes.y + 1e-5));
  float thin = min(1., aL.w * h * persp / .62);
  vLine = vec4(aM.x * life * thin, seed, kind, core);
  float hit = kind < 1.5 && abs(aM.w - uBoost.x) < .5 ? 1. : 0.;
  float pb = kind > 1.5 ? mix(uPole.x, uPole.y, pole) : 0.;
  vEvt = vec4(uBoost.y * hit + pb, uBoost.z, uBoost.w * hit, pole);
  if (kind > .5 && kind < 1.5) {     // plasma ejection climbs the open lines
    vEvt.y = uEject.y;
    vEvt.z = uEject.z * step(abs(aL.x - uEject.x), .5) * mix(.35, 1., hash11(seed * 7. + uEject.w));
  }
  gl_Position = vec4(a * 2. / uRes, 0., 1.);
}
