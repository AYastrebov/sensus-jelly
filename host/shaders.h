/* SPDX-License-Identifier: MIT
 * The jelly's shaders: GLSL ES 1.00, so OpenGL ES 2 is enough.
 * The finishes (jelly, soap, metal, stress) are adapted from Booboink's shaders.js and
 * finishes.js (MIT, SlimeCodex; THIRD-PARTY.md): here without textures, on this mesh.
 * World: the jelly stands on y = 0, about 1 in radius and 1.1 high.
 */
#define GLSL(...) #__VA_ARGS__ "\n"

/* The camera: at EYE, looking down a little. tools/gen_mesh.py has the same EYE,
   and jelly_touch() in jelly.c follows the same rays. */
#define CAMERA GLSL( \
  const highp vec3 EYE = vec3(0.0, 2.6, 5.6); \
  const highp vec3 AHEAD = vec3(0.0, -0.3628, -0.9319); \
  const highp vec3 UP = vec3(0.0, 0.9319, -0.3628); )

/* ---- the body: the springs of jelly.c bend it here ---- */
static const char body_vertex[] = CAMERA GLSL(
  attribute highp vec4 a_pos;
  attribute highp vec4 a_normal;
  uniform highp vec4 u_lens;      /* focal length x, y; 1 for all the bubbles */
  uniform highp vec4 u_lean;      /* first bending mode x, z; second x, z */
  uniform highp vec4 u_body;      /* stretch, bulge, twist, seconds */
  uniform highp vec4 u_poke;      /* where a finger pressed, and how deep */
  uniform highp vec4 u_push;      /* which way it presses */
  varying highp vec3 v_rest;      /* on the unbent body: what is drawn on it moves with it */
  varying highp vec3 v_pos;
  varying highp vec4 v_normal;    /* and how much the skin is stretched here */

  /* Everything is 0 at the foot: the jelly sticks to the floor. */
  highp vec3 bend(highp vec3 p) {
    highp float h = p.y / 1.1;
    highp float first = h * h * (1.5 - 0.5 * h);
    highp float second = h * h * (3.2 - 4.2 * h);
    highp float tall = 1.0 + u_body.x;
    highp float wide = 1.0 + (inversesqrt(tall) - 1.0) * min(1.0, h * 2.5) + u_body.y * 4.0 * h * (1.0 - h);
    highp float a = u_body.z * first;
    highp vec3 q = vec3(p.x - a * p.z, p.y * tall, p.z + a * p.x);
    q.xz = q.xz * wide + u_lean.xy * first + u_lean.zw * second;
    q.y -= 0.35 * dot(u_lean.xy, u_lean.xy) * h + 0.30 * dot(u_lean.xy, p.xz) * first;
    highp vec3 d = p - u_poke.xyz;
    return q + u_push.xyz * (u_poke.w * exp(-6.0 * dot(d, d)) * min(1.0, h * 4.0));
  }
  void main() {
    /* The normal comes from two bent neighbours, so it is right for any sum of modes. */
    highp vec3 p = a_pos.xyz * 2.0;
    highp vec3 n = normalize(a_normal.xyz);
    highp vec3 s = normalize(abs(n.y) < 0.9 ? cross(vec3(0.0, 1.0, 0.0), n) : cross(vec3(1.0, 0.0, 0.0), n));
    highp vec3 t = cross(n, s);
    highp vec3 q = bend(p);
    highp vec3 bent = cross(bend(p + s * 0.02) - q, bend(p + t * 0.02) - q);
    highp float area = max(length(bent), 0.000001);
    v_normal = vec4(bent / area, area / 0.0004 - 1.0);
    v_rest = p;
    v_pos = q;
    highp vec3 e = q - EYE;
    gl_Position = vec4(e.x * u_lens.x, dot(e, UP) * u_lens.y, 0.0, dot(e, AHEAD));
  }
);

static const char ground_vertex[] = GLSL(
  attribute highp vec4 a_pos;
  varying highp vec2 v_screen;
  void main() { v_screen = a_pos.xy; gl_Position = vec4(a_pos.xy, 0.0, 1.0); }
);

/* ---- fragment shaders. Colours are display values, not linear ones. ----
   "#define LOOK n" goes before this text: 0 jelly, 1 soap bubble, 2 liquid metal, 3 stress map. */
#define FRAGMENT_HEAD \
  "#ifdef GL_OES_standard_derivatives\n" \
  "#extension GL_OES_standard_derivatives : enable\n" \
  "#endif\n" \
  "#ifdef GL_FRAGMENT_PRECISION_HIGH\n" \
  "precision highp float;\n" \
  "#else\n" \
  "precision mediump float;\n" \
  "#endif\n" \
  "#ifdef GL_OES_standard_derivatives\n" \
  "#define WIDTH(x, other) max(fwidth(x), 0.00001)\n" \
  "#else\n" \
  "#define WIDTH(x, other) (other)\n" \
  "#endif\n" \
  /* less than one step of 8 bits, against bands in the dark */ \
  "float grain() { return (fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584)))) - 0.5) / 255.0; }\n"

static const char ground_fragment[] = FRAGMENT_HEAD CAMERA
  "#if LOOK == 0\n"
  "const vec3 GLOW = vec3(0.42, 0.07, 0.145); const vec3 CAST = vec3(0.62, 0.045, 0.10);\n"
  "#elif LOOK == 1\n"
  "const vec3 GLOW = vec3(0.075, 0.075, 0.19); const vec3 CAST = vec3(0.12, 0.15, 0.30);\n"
  "#elif LOOK == 2\n"
  "const vec3 GLOW = vec3(0.27, 0.285, 0.335); const vec3 CAST = vec3(0.03);\n"
  "#else\n"
  "const vec3 GLOW = vec3(0.153, 0.20, 0.267); const vec3 CAST = vec3(0.02);\n"
  "#endif\n"
  GLSL(
  uniform highp vec4 u_lens;
  uniform highp vec4 u_lean;
  varying highp vec2 v_screen;
  const vec3 PAGE = vec3(0.0627, 0.0941, 0.1255);      /* #101820 */
  void main() {
    vec3 ray = AHEAD + vec3(v_screen.x / u_lens.x, 0.0, 0.0) + UP * (v_screen.y / u_lens.y);
    /* the backdrop: a glow behind the body, gone before the edge of the viewport */
    vec2 g = vec2(v_screen.x / u_lens.x * u_lens.y, v_screen.y);
    g.x *= 0.80;
    float glow = exp(-1.5 * dot(g, g)) * smoothstep(1.0, 0.30, length(v_screen));
    vec3 c = PAGE + GLOW * glow;
    /* the floor: the body's shadow, and the light that came through it */
    vec2 p = EYE.xz + ray.xz * (EYE.y / max(0.05, -ray.y));
    vec2 q = p - vec2(0.24, 0.16) - u_lean.xy * 0.5;
    float shade = 1.0 - smoothstep(0.62, 1.42, length(q));
    float foot = 1.0 - smoothstep(0.86, 1.16, length(p));
    vec2 rim = smoothstep(vec2(1.0), vec2(0.60, 0.80), abs(v_screen));
    c *= 1.0 - (0.62 * shade + 0.30 * foot) * rim.x * rim.y;
    vec2 k = q - vec2(0.30, 0.52);
    vec2 room_left = smoothstep(vec2(1.0), vec2(0.35, 0.60), abs(v_screen));
    c += CAST * (exp(-5.0 * dot(k, k)) * (1.0 - 0.7 * foot) * room_left.x * room_left.y);
    gl_FragColor = vec4(c + grain() * min(1.0, glow * 40.0), 1.0);
  }
);

static const char body_fragment[] = FRAGMENT_HEAD CAMERA GLSL(
  uniform highp vec4 u_lens;
  uniform highp vec4 u_lean;
  uniform highp vec4 u_body;
  varying highp vec3 v_rest;
  varying highp vec3 v_pos;
  varying highp vec4 v_normal;

  /* From here on x is right, y up and z towards the camera. */
  vec3 seen(vec3 d) { return vec3(d.x, dot(d, UP), -dot(d, AHEAD)); }

  float card(vec2 at, vec2 low, vec2 high, float soft) {
    vec2 s = smoothstep(low - soft, low + soft, at) * (1.0 - smoothstep(high - soft, high + soft, at));
    return s.x * s.y;
  }
  /* A photographer's studio: a pale sweep, a dark horizon, softboxes. */
  float room(vec3 r, float soft) {
    float sweep = mix(0.07, 0.42, smoothstep(0.02, 0.30 + soft, r.y));
    sweep = mix(sweep, 0.88, smoothstep(0.50, 0.93, r.y));
    sweep = mix(sweep, 0.72, smoothstep(-0.28, -0.85, r.y));
    vec2 at = vec2(atan(r.x, r.z), r.y);
    sweep = mix(sweep, 0.06, card(at, vec2(0.18, -0.08), vec2(1.00, 0.68), soft));
    sweep = mix(sweep, 1.0, card(at, vec2(-1.30, 0.26), vec2(-0.52, 0.82), soft));
    sweep = mix(sweep, 0.95, card(at, vec2(-0.30, 0.74), vec2(0.85, 0.92), soft));
    sweep = mix(sweep, 1.0, card(at, vec2(1.22, -0.18), vec2(1.52, 0.76), soft));
    return mix(sweep, 0.95, card(at, vec2(-2.04, -0.20), vec2(-1.85, 0.80), soft));
  }
  float glint(vec3 r, vec3 axis, float focus) { return pow(max(0.0, dot(r, normalize(axis))), focus); }
)
  "#if LOOK == 0\n"
GLSL(
  /* The way from p along d until the body ends, taking it for an ellipsoid. */
  float way(vec3 p, vec3 d) {
    vec3 k = vec3(1.0, 1.45, 1.0);
    vec3 a = (p - vec3(u_lean.x * 0.45, 0.46, u_lean.y * 0.45)) * k;
    vec3 b = d * k;
    float bb = dot(b, b);
    float ab = dot(a, b);
    return max(0.0, (sqrt(max(0.0, ab * ab - bb * (dot(a, a) - 1.5))) - ab) / bb);
  }
  /* Trapped air: x how much of the pixel it covers, y its shine. */
  vec2 pockets(vec2 p) {
    vec2 id = floor(p);
    vec3 seed = fract(sin(vec3(dot(id, vec2(12.99, 78.23)), dot(id, vec2(39.35, 11.14)), dot(id, vec2(73.16, 52.24)))) * 437.585);
    vec2 q = fract(p) - 0.23 - 0.54 * seed.xy;
    float rad = 0.045 + 0.13 * seed.z * seed.z;
    float aa = clamp(0.6 * WIDTH(p.x, 0.03) + 0.6 * WIDTH(p.y, 0.03), 0.004, 1.0);
    float d = length(q);
    float air = 1.0 - smoothstep(rad - aa, rad + aa, d);
    float rim = 1.0 - smoothstep(0.0, aa + 0.24 * rad, abs(d - rad));
    float shine = 1.0 - smoothstep(0.0, aa + 0.45 * rad, length(q + vec2(0.37, -0.42) * rad));
    float keep = step(0.66, fract(seed.x * 42.1 + seed.y * 7.3)) * (1.0 - smoothstep(0.07, 0.31, aa));
    return vec2(air, 0.66 * rim * smoothstep(-rad, rad, q.x - q.y) + shine) * keep;
  }
  vec3 finish(vec3 n, vec3 v, vec3 r, float face, vec3 wn, vec3 wv) {
    vec3 through_body = refract(-wv, wn, 0.735);
    vec3 ray = seen(through_body);
    float path = clamp(way(v_pos, through_body) / 2.1, 0.0, 1.0) * (0.50 + 0.50 * face);
    vec3 through = exp(-vec3(0.69, 5.4, 5.5) * path);
    float back = smoothstep(0.02, 0.40, dot(ray.xy, vec2(-0.42, 0.93)));
    vec3 c = through * (0.50 + 1.25 * back + 0.35 * (1.0 - face));
    c += vec3(0.37, 0.009, 0.026) * (1.0 - path) + vec3(0.42, 0.055, 0.008) * back;
    /* two layers of air at different depths, so they slide against each other */
    vec2 p = v_rest.xy + v_rest.z * vec2(0.33, -0.36);
    vec2 air = pockets((p + ray.xy * 0.05) * 8.5);
    if (u_lens.z > 0.5) air += 0.5 * pockets((p + ray.xy * 0.20) * 14.0 + 7.0);
    air *= smoothstep(0.25, 0.55, face);
    c = c * (1.0 - air.x * 0.30) + air.y * vec3(0.62, 0.27, 0.21);
    float spec = room(r, 0.10);
    float fresnel = pow(1.0 - face, 3.6);
    float wet = glint(r, vec3(-0.66, 0.72, 0.48), 66.0) + 0.65 * glint(r, vec3(0.7, 0.15, -0.31), 40.0);
    c += spec * spec * (0.12 + fresnel * 0.60) + 0.20 * pow(spec, 8.0) + wet * 0.75;
    return c + 0.26 * fresnel;
  }
)
  "#elif LOOK == 1\n"
GLSL(
  vec3 finish(vec3 n, vec3 v, vec3 r, float face, vec3 wn, vec3 wv) {
    float time = u_body.w * 0.34;
    vec2 eddy = (v_rest.xy + vec2(0.34, -0.24) * v_rest.z) * 5.0;
    eddy += 1.27 * sin(eddy.yx * 0.77 + time + sin(eddy * 0.55 - time));
    eddy += 0.84 * sin(eddy.yx * 1.63 + cos(eddy.xy + time));
    /* the film drains: thick at the foot, thin on top */
    float film = 720.0 - 330.0 * v_rest.y + 34.0 * sin(eddy.x * 0.9) + 16.0 * sin(eddy.y * 1.7);
    float way = 2.0 * film * sqrt(1.33 * 1.33 - 1.0 + face * face);
    vec3 colour = 0.5 - 0.5 * cos(6.2831853 * way / vec3(650.0, 530.0, 445.0));
    colour.b += 0.35 * colour.g;
    float light = room(r, 0.10);
    float fresnel = pow(1.0 - face, 2.2);
    vec3 c = vec3(0.018, 0.025, 0.06) + colour * (0.15 + light * 0.41 + fresnel * 1.3);
    c += vec3(0.01, 0.035, 0.1) * (1.0 - face * 0.6);
    float white = glint(r, vec3(-0.72, 0.79, 0.21), 137.0) + 0.72 * glint(r, vec3(0.8, 0.3, -0.42), 122.0);
    return c + white + 0.45 * fresnel + 0.15 * light * light * light * light;
  }
)
  "#elif LOOK == 2\n"
GLSL(
  vec3 finish(vec3 n, vec3 v, vec3 r, float face, vec3 wn, vec3 wv) {
    float time = u_body.w;
    vec2 p = v_rest.xy + v_rest.z * vec2(0.17, -0.24);
    vec2 flow = sin(p.yx * 9.0 + 2.1 * sin(p * 4.5 + time) - 2.0 * time);
    r = reflect(-v, normalize(n + vec3(flow * 0.022, 0.0)));
    float a = 0.30 + 0.12 * sin(time * 0.58);
    r.xy = mat2(cos(a), sin(a), -sin(a), cos(a)) * r.xy;
    vec3 silver = room(r, 0.05) * vec3(0.96, 0.98, 1.02);
    float strip = r.x - 0.44 * r.z + 0.24 * r.y;
    float gleam = exp(-170.0 * strip * strip) * smoothstep(-0.42, 0.46, r.z);
    silver += (1.0 - silver) * gleam * 0.80;
    return silver * 1.02 + vec3(0.73, 0.84, 1.0) * pow(1.0 - face, 5.0);
  }
)
  "#else\n"
GLSL(
  vec3 finish(vec3 n, vec3 v, vec3 r, float face, vec3 wn, vec3 wv) {
    float light = 0.5 + 0.5 * dot(n, normalize(vec3(-0.65, 0.82, 0.68)));
    float strain = abs(v_normal.w);
    vec3 hot = mix(vec3(1.0, 0.77, 0.155), vec3(0.98, 0.075, 0.035), smoothstep(0.08, 0.40, strain));
    vec3 cold = mix(vec3(0.1, 0.8, 1.0), vec3(0.08, 0.19, 0.96), smoothstep(0.08, 0.40, strain));
    vec3 map = mix(vec3(0.85, 0.9, 0.95), v_normal.w < 0.0 ? cold : hot, smoothstep(0.01, 0.14, strain));
    float bands = strain * 12.0;
    float aa = max(0.008, WIDTH(bands, 0.05));
    float contour = (1.0 - smoothstep(0.0, aa, abs(fract(bands + 0.5) - 0.5))) * smoothstep(0.5, 0.95, bands) * (1.0 - smoothstep(0.24, 0.68, aa));
    return map * (0.39 + 0.63 * light - 0.15 * contour) + 0.14 * pow(1.0 - face, 3.0);
  }
)
  "#endif\n"
GLSL(
  void main() {
    vec3 wn = normalize(v_normal.xyz);
    vec3 wv = normalize(EYE - v_pos);
    vec3 n = seen(wn);
    vec3 v = seen(wv);
    float face = clamp(dot(n, v), 0.0, 1.0);
    vec3 c = finish(n, v, reflect(-v, n), face, wn, wv);
    c *= mix(0.42, 1.0, smoothstep(0.0, 0.38, v_rest.y));   /* less light reaches the foot */
    gl_FragColor = vec4(clamp(c + grain(), 0.0, 1.0), 1.0);
  }
);
