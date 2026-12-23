// Fixed sky: one quad per star from the catalog derived from the reference.
layout(location = 0) in vec4 aStar;    // x, y, flux, r
layout(location = 1) in vec4 aStar2;   // g, b, phase, twinkles
uniform vec2 uRes;
uniform float uTime, uLoop, uTwinkle;  // uTwinkle < 0: static pass
out vec2 vPx;
flat out vec3 vCol;
flat out float vSigma, vFlux;
void main() {
  vec2 q = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2. - 1.;
  float flux = aStar.z, h = uRes.y / 1080.;
  float gain = 1.;
  if (uTwinkle >= 0.) {
    // Only the variation goes here, added to the static sky.
    float f1 = mix(.06, .17, aStar2.z), f2 = mix(.11, .29, fract(aStar2.z * 7.3));
    f1 = max(1., floor(f1 * uLoop + .5)) / uLoop;
    f2 = max(1., floor(f2 * uLoop + .5)) / uLoop;
    float w = sin(TAU * (f1 * uTime + aStar2.z)) * sin(TAU * f2 * uTime);
    gain = uTwinkle * max(0., w);
  }
  float mag = pow(flux, .80);
  vSigma = h * (.52 + .62 * sqrt(mag));
  vFlux = flux;
  vCol = vec3(aStar.w, aStar2.xy) * gain * (.022 + 1.75 * mag);
  float ext = max(2.6, vSigma * (flux > .35 ? 26. : 6.5));
  vPx = q * ext;
  vec2 p = aStar.xy * vec2(uRes.y / uRes.x, 1.) * 2.;
  gl_Position = vec4(p + vPx * 2. / uRes, 0., 1.);
}
