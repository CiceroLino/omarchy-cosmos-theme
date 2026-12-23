// Gas texture in (angle, radius). Repeats 4 times around the disc and closes in x.
in vec2 vUv;
out vec4 o;
float ring(float x, float y, float fx, float fy, float seed) {   // noise periodic in x
  vec2 p = vec2(x * fx, y * fy), i = floor(p), f = fract(p);
  f = f * f * (3. - 2. * f);
  #define N(a, b) hash13(vec3(mod(i.x + a, fx), i.y + b, seed))
  return mix(mix(N(0., 0.), N(1., 0.), f.x), mix(N(0., 1.), N(1., 1.), f.x), f.y);
}
void main() {
  float y = vUv.y, x = vUv.x + y * 1.35;                 // spiral arms, dragged by the rotation
  float bend = ring(x, y, 3., 5., 1.) - .5;
  x += bend * .10;
  float yy = y + (ring(x, y, 4., 7., 2.) - .5) * .05;
  float big = .6 * ring(x, yy, 3., 6., 3.) + .4 * ring(x, yy, 6., 13., 4.);
  float a = 0., s = 0., w = 1., fx = 4., fy = 26.;
  for (int k = 0; k < 6; k++) { a += w * ring(x, yy, fx, fy, 10. + float(k)); s += w; w *= .66; fx *= 2.; fy *= 1.75; }
  a /= s;
  float n = smoothstep(.26, .74, a * .72 + big * .34);
  n *= .45 + .85 * smoothstep(.25, .75, big);
  float spark = smoothstep(.80, .97, ring(x, yy, 9., 34., 40.)) * smoothstep(.45, .8, big);
  o = vec4(clamp(n * .86 + spark * .30, 0., 1.), 0., 0., 1.);
}
