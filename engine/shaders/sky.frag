in vec2 vPx;
flat in vec3 vCol;
flat in float vSigma, vFlux;
out vec4 o;
void main() {
  float d2 = dot(vPx, vPx) / (vSigma * vSigma), d = sqrt(d2);
  float core = exp(-.5 * d2);
  float wing = .020 / (1. + d2 * .35) * smoothstep(6.5, 3., d);
  float i = core + wing;
  if (vFlux > .35) {   // the brightest keep a trace of the reference's diffraction spikes
    vec2 a = abs(vPx) / vSigma;
    float s = exp(-a.x * a.x * 3.) * exp(-a.y * .26) + exp(-a.y * a.y * 3.) * exp(-a.x * .26);
    i += .055 * s * smoothstep(.35, 1.0, vFlux) + .012 * exp(-d * .32);
  }
  vec3 c = mix(vCol, vec3(dot(vCol, vec3(.33))) * 1.2, .38 * core);
  o = vec4(c * i, 1.);
}
