in vec3 vPos;
in float vAcross, vHalf, vS, vR;
flat in vec4 vLine, vEvt;
out vec4 o;
uniform float uTime, uLoop, uDist, uPulse, uFieldGain, uPxR;
uniform vec2 uEnergy;               // energy propagation period, in s

float per(float lo, float hi, float k) {
  float f = 1. / mix(lo, hi, hash11(k));
  return max(1., floor(f * uLoop + .5)) / uLoop;
}

void main() {
  float d = abs(vAcross), w = vLine.w, seed = vLine.y;
  float edge = 1. - d / vHalf;
  float fil = exp(-(d * d) / (w * w)) + .13 * exp(-d / (w * 1.9)) * edge;
  float I = vLine.x * fil;
  // Below visibility: bail out before computing noise. The luminous beads are wider.
  if (I < .0012 && d > w * 5.) { o = vec4(0.); return; }
  vec3 col;

  if (vLine.z > 1.5) {
    float rise = max(vR - 1., 0.);
    I *= 3.0 * exp(-vS * 2.4) * (1. - vS) * (.72 + .56 * vnoise(vec3(seed * 400., rise * 9., 2.)));
    I *= 1. + vEvt.x;
    col = mix(CORE, PLASMA, smoothstep(0., .55, vS));
  } else {
    // Falloff with distance: intense near the star, almost nothing far away.
    float fall = 1. / (1. + .20 * pow(max(vR - 1., 0.), 1.35));
    float grain = .55 + .9 * vnoise(vec3(vS * 34., seed * 91., 0.));
    grain *= .7 + .6 * vnoise(vec3(vS * 110., seed * 47., vAcross / w * .8));
    // Energy pulses: gaussians with a tail running along the arc.
    float pk = 0.;
    for (int i = 0; i < 3; i++) {
      float k = seed * 131. + float(i) * 17.;
      if (hash11(k + 1.) > (i == 0 ? .92 : .55)) continue;
      float pos = fract(uTime * per(uEnergy.x, uEnergy.y, k) + hash11(k + 2.));
      float dir = hash11(k + 4.) > .5 ? 1. : -1.;
      float x = (dir > 0. ? vS : 1. - vS) - pos;
      float g = x > 0. ? exp(-x * x * 5200.) : exp(x * 34.);
      pk += g * smoothstep(0., .12, pos) * smoothstep(1., .88, pos) * mix(.35, 1., hash11(k + 5.));
    }
    float ev = vS - vEvt.y;
    pk += vEvt.z * (ev > 0. ? exp(-ev * ev * 1600.) : exp(ev * (vLine.z > .5 ? 11. : 16.)));
    // Fixed knots, like the luminous beads in the reference.
    float knot = smoothstep(.80, .97, vnoise(vec3(vS * 22., seed * 200., 9.)));
    float bead = smoothstep(.82, .97, vnoise(vec3(vS * 9. + seed * 60., seed * 90., 4.)));
    float glow = vLine.x * fall * bead * (1.5 * exp(-(d * d) / (w * w * 2.2)) + .55 * exp(-(d * d) / (w * w * 9.)));
    // Thick arcs are bundles: fine striations running along their length.
    float thick = smoothstep(1.4, 2.6, w * 110.7 / uPxR);
    float rope = vnoise(vec3(vAcross / w * 2.1 + sin(vS * 60. + seed * 9.) * .7, vS * 46., seed * 70.));
    grain *= mix(1., .35 + 1.3 * rope, thick);
    I = I * fall * .82 * (grain + 2.8 * pk + 1.3 * knot) * (1. + vEvt.x) + glow;
    float open = vLine.z > .5 ? smoothstep(1., .45, vS) : 1.;
    I *= open * smoothstep(9.5, 4.5, vR);
    float hot = clamp(pk * .9 + knot * .4 + bead * .9 + vEvt.x * .15, 0., 1.);
    vec3 near = mix(ELECTRIC_BLUE, PLASMA, .45), far = vec3(.060, .250, .400);
    col = mix(near, far, smoothstep(1.3, 4.0, vR));
    col = mix(col, STELLAR, hot * .85);
    col = mix(col, CORE, exp(-d * d / (w * w) * 2.) * hot * .6);
  }

  if (I < .0004) { o = vec4(0.); return; }
  // Exact occlusion: does the camera → point ray cross the sphere before reaching it?
  vec3 cam = vec3(0., 0., uDist), rd = vPos - cam;
  float len = length(rd); rd /= len;
  float b = -dot(cam, rd);
  float imp = sqrt(max(dot(cam, cam) - b * b, 0.));      // impact parameter
  float behind = step(b, len);
  float vis = mix(1., smoothstep(-.5, .8, (imp - 1.) * uPxR), behind);
  if (behind < .5) {                                     // passing in front of the disc
    float over = smoothstep(1.02, .92, imp);
    I *= mix(1., 5.5, over);
    col = mix(col, CORE * 1.15, .85 * over);
  }
  o = vec4(col * I * vis * uPulse * uFieldGain, 1.);
}
