// Light around a Schwarzschild black hole. Unit: Schwarzschild radius.
// This runs only once per resolution; the animation only reads the result.
uniform vec2 uRes;
const float R_IN = 3.0, R_OUT = 13.0, CAM = 31.0, FOCAL = 1.08, INC = .140, ROLL = -.16;

vec2 shade(vec3 p, vec3 dir) {          // apparent brightness and temperature
  float r = length(p.xz);
  float edge = smoothstep(R_IN, R_IN + .55, r) * smoothstep(R_OUT, R_OUT * .40, r);
  vec3 vel = normalize(vec3(-p.z, 0., p.x)) * sqrt(.5 / r);
  float g = sqrt(max(1. - 1.5 / r, 0.)) / (1. + dot(vel, dir));   // Doppler and gravity
  float t = pow(R_IN / r, .75);
  return vec2(edge * pow(g, 2.4) * pow(t, 2.1) * 3.1, t * mix(1., g, .85));
}

vec3 heat(float t) {
  vec3 c = mix(vec3(.42, .045, .006), vec3(1.0, .30, .055), smoothstep(.22, .60, t));
  c = mix(c, vec3(1.0, .70, .36), smoothstep(.55, .88, t));
  return mix(c, vec3(1.0, .93, .82), smoothstep(.85, 1.15, t));
}

struct Ray { vec4 hit; vec4 light; vec3 rest; float tr; vec3 dir; bool fell; };

Ray trace(vec2 q) {
  Ray R; R.hit = vec4(0.); R.light = vec4(0.); R.rest = vec3(0.); R.tr = 1.; R.fell = false;
  q = mat2(cos(ROLL), -sin(ROLL), sin(ROLL), cos(ROLL)) * q;
  vec3 cam = CAM * vec3(0., sin(INC), cos(INC)), f = -normalize(cam), rt = vec3(1., 0., 0.), up = cross(rt, f);
  vec3 p = cam, v = normalize(f * FOCAL + rt * q.x + up * q.y), h = cross(p, v);
  float h2 = dot(h, h);
  int n = 0;
  for (int i = 0; i < 420; i++) {
    float r = length(p);
    if (r < 1.) { R.fell = true; break; }
    if (r > CAM * 1.15 && dot(p, v) > 0.) break;
    float dt = clamp(.055 * r * r / (r + 1.5), .012, 1.4);
    if (abs(p.y) < 1.2 && r < R_OUT + 2.) dt = min(dt, .22);
    vec3 vm = v - 1.5 * h2 * p / pow(r, 5.) * dt * .5, pm = p + v * dt * .5, np = p + vm * dt;
    v -= 1.5 * h2 * pm / pow(length(pm), 5.) * dt;
    if (p.y * np.y < 0.) {
      vec3 c = mix(p, np, p.y / (p.y - np.y));
      float rr = length(c.xz);
      if (rr > R_IN && rr < R_OUT) {
        vec2 s = shade(c, normalize(v));
        vec2 pr = vec2(atan(c.z, c.x), rr);
        if (n == 0) { R.hit.xy = pr; R.light.xy = s; }
        else if (n == 1) { R.hit.zw = pr; R.light.zw = s; }
        else { R.rest += R.tr * heat(s.y) * s.x * .55; R.tr *= .5; }   // photon ring: fixed
        n++;
      }
    }
    p = np;
  }
  vec3 d = normalize(v);
  R.dir = vec3(dot(d, rt), dot(d, up), dot(d, f));
  return R;
}
