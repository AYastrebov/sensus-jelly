/* SPDX-License-Identifier: MIT
 * Jelly: a small native GLES renderer for the kit's QML tile host.
 *
 * This is intentionally not a Three.js/WebGL port. The springs here are a handful of
 * bending, stretching and twisting modes; the vertex shader bends one fixed mesh by
 * them and the fragment shader makes it look like jelly (shaders.h). Two draw calls:
 * the ground, then the body, whose triangles are already sorted far to near. There is
 * no depth buffer, texture or per-frame upload. On ES 3 it draws through a vertex array
 * and a framebuffer with 4 samples, for smooth edges; ES 2 is the fallback, with plain ones.
 * The spring approach was studied from Booboink (MIT, SlimeCodex); see
 * THIRD-PARTY.md. All host moments run on Qt's thread.
 */
#include "tile.h"
#include "log.h"
#include <ihu/gles2.h>

/* As it lies in the vertex buffer: normalized shorts and bytes. */
typedef struct { short pos[4]; signed char normal[4]; } JellyVertex;
#include "mesh.h"
#include "shaders.h"

/* Constants used by the existing kit screen hosts but not declared by its SDK header. */
enum { GL_CURRENT_PROGRAM = 0x8B8D, GL_ARRAY_BUFFER_BINDING = 0x8894,
       GL_VERTEX_ATTRIB_ARRAY_ENABLED = 0x8622, GL_VERTEX_ATTRIB_ARRAY_SIZE = 0x8623,
       GL_VERTEX_ATTRIB_ARRAY_STRIDE = 0x8624, GL_VERTEX_ATTRIB_ARRAY_TYPE = 0x8625,
       GL_VERTEX_ATTRIB_ARRAY_NORMALIZED = 0x886A, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING = 0x889F,
       GL_VERTEX_ATTRIB_POINTER = 0x8645, GL_SAMPLES = 0x80A9, GL_VERTEX_ARRAY_BINDING = 0x85B5,
       GL_ELEMENT_ARRAY_BUFFER_BINDING = 0x8895, GL_CULL_FACE_MODE = 0x0B45, GL_FRONT_FACE = 0x0B46,
       GL_READ_FRAMEBUFFER_ = 0x8CA8, GL_DRAW_FRAMEBUFFER_ = 0x8CA9, GL_DRAW_FRAMEBUFFER_BINDING_ = 0x8CA6,
       GL_READ_FRAMEBUFFER_BINDING_ = 0x8CAA, GL_RENDERBUFFER_ = 0x8D41, GL_RENDERBUFFER_BINDING_ = 0x8CA7,
       GL_COLOR_ATTACHMENT0_ = 0x8CE0, GL_FRAMEBUFFER_COMPLETE_ = 0x8CD5, GL_RGBA8_ = 0x8058, GL_COLOR_BIT = 0x4000 };

/* Required ES 2 calls: a missing export selects the static fallback. */
#define GL(X) \
  X(GLuint, glCreateShader, (GLenum)) \
  X(void, glShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
  X(void, glCompileShader, (GLuint)) \
  X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
  X(GLuint, glCreateProgram, (void)) \
  X(void, glAttachShader, (GLuint, GLuint)) \
  X(void, glBindAttribLocation, (GLuint, GLuint, const char *)) \
  X(void, glLinkProgram, (GLuint)) \
  X(void, glDeleteShader, (GLuint)) \
  X(void, glDeleteProgram, (GLuint)) \
  X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
  X(void, glUseProgram, (GLuint)) \
  X(GLboolean, glIsProgram, (GLuint)) \
  X(void, glBindBuffer, (GLenum, GLuint)) \
  X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, glGetIntegerv, (GLenum, GLint *)) \
  X(const GLubyte *, glGetString, (GLenum)) \
  X(GLboolean, glIsEnabled, (GLenum)) \
  X(void, glEnable, (GLenum)) \
  X(void, glDisable, (GLenum)) \
  X(void, glGetVertexAttribiv, (GLuint, GLenum, GLint *)) \
  X(void, glGetVertexAttribPointerv, (GLuint, GLenum, void **)) \
  X(void, glEnableVertexAttribArray, (GLuint)) \
  X(void, glDisableVertexAttribArray, (GLuint)) \
  X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
  X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
  X(void, glDrawElements, (GLenum, GLsizei, GLenum, const void *)) \
  X(GLint, glGetUniformLocation, (GLuint, const char *)) \
  X(void, glUniform4fv, (GLint, GLsizei, const GLfloat *)) \
  X(void, glCullFace, (GLenum)) \
  X(void, glFrontFace, (GLenum)) \
  X(void, glGenBuffers, (GLsizei, GLuint *)) \
  X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
  X(void, glFinish, (void)) \
  X(GLenum, glGetError, (void))
#define X(r, n, a) static r (*p_##n) a;
GL(X)
#undef X

/* Optional: ES 3 vertex arrays, and a framebuffer with several samples a pixel. */
#define GL_ES3(X) \
  X(void, glGenVertexArrays, (GLsizei, GLuint *)) \
  X(void, glBindVertexArray, (GLuint)) \
  X(void, glDeleteVertexArrays, (GLsizei, const GLuint *)) \
  X(GLboolean, glIsVertexArray, (GLuint)) \
  X(void, glGenFramebuffers, (GLsizei, GLuint *)) \
  X(void, glBindFramebuffer, (GLenum, GLuint)) \
  X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
  X(void, glGenRenderbuffers, (GLsizei, GLuint *)) \
  X(void, glBindRenderbuffer, (GLenum, GLuint)) \
  X(void, glDeleteRenderbuffers, (GLsizei, const GLuint *)) \
  X(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
  X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
  X(GLenum, glCheckFramebufferStatus, (GLenum)) \
  X(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))
#define X(r, n, a) static r (*p_##n) a;
GL_ES3(X)
#undef X

typedef struct {
  GLint enabled, size, stride, type, normalized, buffer;
  void *pointer;
} AttribState;

enum { ATTRIBS = 2, UNIFORMS = 5 };           /* position and normal; the names in uniform_names */
typedef struct { GLuint id; GLint at[UNIFORMS]; } Program;

static int gl_state;                         /* 0: not compiled, 1: ready, -1: unavailable */
enum { LOOKS = 4 };                          /* LOOK in shaders.h, lookNames in main.qml */
static Program grounds[LOOKS], bodies[LOOKS]; /* made when a look is first wanted */
static int look;
static int refused[LOOKS];                   /* this driver does not take the look's shaders: it is left out */
static DWORD moving;                         /* milliseconds, for the looks that flow */
static GLuint vertex_array, vertex_buffer, index_buffer;
static int vao_state;                        /* 0: not tried, 1: usable, -1: use ES 2 */
static GLuint smooth_frame[2], smooth_colour[2];   /* as large as the viewport: 4 samples a pixel, and 1 */
static int smooth_state;                     /* 0: not tried, 1: usable, -1: draw on the window itself */
static int smooth_w, smooth_h, smooth_many, smooth_reported;

/* How finely it is drawn, best first; qualityNames in main.qml. A unit that cannot keep up
   moves down, the tile and the full screen each by themselves, and never up again before the
   next start: a picture that changes back and forth would be worse than a plain one. */
enum { FULL_QUALITY, PLAIN_EDGES, FEW_BUBBLES, SMALL_PICTURE, QUALITIES };
enum { FPS_ENOUGH = 40, SLOW_REPORTS = 2 };  /* a frame too late for 60 a second probably comes at 30 */
static int quality[2], quality_fixed[2];     /* [0] tile, [1] full screen */
static unsigned fps_before[2];               /* at full quality, when it was given up */
static int is_full, slow_reports, unsettled, time_next;
static int vao_reported;                     /* the first VAO draw and restore have been checked */
static int visible, fast_on, dragging;
static int view_x, view_y, view_w, view_h;
static DWORD last_tick, last_draw, fps_at;
static unsigned frames, draws;

/* One damped spring, in mesh units (the jelly is about 1 in radius and 1.1 high). */
typedef struct { float at, speed, target; } Spring;
static Spring lean_x, lean_z;                /* the whole body bends */
static Spring wave_x, wave_z;                /* second bending mode: the top swings against the middle */
static Spring stretch, bulge, twist, poke;
static float poke_x, poke_y, poke_z, push_x, push_y, push_z;
static float press_x, press_y, base_x, base_s, grip;
static float lens_x, lens_y;                 /* the camera's focal lengths for this viewport */
static DWORD owed;                           /* milliseconds not yet simulated */

static float clampf(float v, float low, float high)
{
  return v < low ? low : v > high ? high : v;
}

static void status(const wchar_t *text)
{
  tile_set_text("status", text, (int)ihu_wcslen(text));
}

/* app_log's %s takes a wide string. GL's strings are ASCII, and the extension
   string can be longer than one log line, so split it without dropping any. */
static void log_gl_text(const wchar_t *name, const GLubyte *text)
{
  wchar_t part[385];
  int number = 0;
  if (!text) { ihu_log(L"[jelly] GL %s: unavailable", name); return; }
  do {
    int n = 0;
    while (text[n] && n < 384) { part[n] = (wchar_t)text[n]; n++; }
    part[n] = 0;
    if (number) ihu_log(L"[jelly] GL %s continued %d: %s", name, number, part);
    else ihu_log(L"[jelly] GL %s: %s", name, part);
    number++;
    text += n;
  } while (*text);
}

static void log_graphics(void)
{
  GLint samples = -1;
  log_gl_text(L"vendor", p_glGetString(GL_VENDOR));
  log_gl_text(L"renderer", p_glGetString(GL_RENDERER));
  log_gl_text(L"version", p_glGetString(GL_VERSION));
  log_gl_text(L"extensions", p_glGetString(GL_EXTENSIONS));
  p_glGetIntegerv(GL_SAMPLES, &samples);
  ihu_log(L"[jelly] GL samples %d", samples);
}

static int jelly_load(void)
{
  HANDLE dll = LoadLibraryW(L"libGLESv2.dll");
  if (!dll) { ihu_log(L"[jelly] libGLESv2.dll: error %u", GetLastError()); return 0; }
#define X(r, n, a) if (!(p_##n = GetProcAddressW(dll, L## #n))) { ihu_log(L"[jelly] libGLESv2.dll has no " L## #n); return 0; }
  GL(X)
#undef X
#define X(r, n, a) p_##n = GetProcAddressW(dll, L## #n);
  GL_ES3(X)
#undef X
  return 1;
}

static int es3_version(void)
{
  static const char prefix[] = "OpenGL ES 3";
  const GLubyte *version = p_glGetString(GL_VERSION);
  int i;
  if (!version) return 0;
  for (i = 0; prefix[i]; i++) if (version[i] != (GLubyte)prefix[i]) return 0;
  return 1;
}

/* Buffers and both attributes, into whatever vertex array is bound. */
static void bind_mesh(void)
{
  p_glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer);
  p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer);
  p_glEnableVertexAttribArray(0);
  p_glEnableVertexAttribArray(1);
  p_glVertexAttribPointer(0, 4, GL_SHORT, GL_TRUE, sizeof(JellyVertex), (const void *)0);
  p_glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(JellyVertex), (const void *)sizeof(jelly_vertices[0].pos));
}

/* Try the ES 3 object without changing the frame's rendering state. The caller
   runs this after the first ES 2 draw and after restoring Qt's state. */
static void vao_set_up(void)
{
  GLint old = 0, old_buffer = 0;
  GLboolean valid = 0;
  GLenum error;
  if (vao_state != 0) return;
  vao_state = -1;
  if (!p_glGenVertexArrays || !p_glBindVertexArray || !p_glDeleteVertexArrays || !p_glIsVertexArray ||
      !es3_version()) {
    ihu_log(L"[jelly] ES 3 vertex-array path unavailable; using ES 2 restore");
    return;
  }
  p_glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old);
  p_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_buffer);
  error = p_glGetError();
  if (error) {
    ihu_log(L"[jelly] ES 3 vertex-array query error %u; using ES 2 restore", error);
    return;
  }
  p_glGenVertexArrays(1, &vertex_array);
  p_glBindVertexArray(vertex_array);
  valid = p_glIsVertexArray(vertex_array);
  bind_mesh();                               /* the vertex array remembers all of it */
  p_glBindVertexArray((GLuint)old);
  p_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)old_buffer);
  error = p_glGetError();
  if (error || !valid || !vertex_array) {
    if (vertex_array) p_glDeleteVertexArrays(1, &vertex_array);
    vertex_array = 0;
    ihu_log(L"[jelly] ES 3 vertex-array probe error %u, valid %d; using ES 2 restore", error, valid);
    return;
  }
  vao_state = 1;
  ihu_log(L"[jelly] ES 3 vertex-array path ready");
}

static void smooth_drop(void)
{
  /* the name 0 is ignored */
  if (smooth_frame[1]) p_glDeleteFramebuffers(2, smooth_frame);
  if (smooth_colour[1]) p_glDeleteRenderbuffers(2, smooth_colour);
  smooth_frame[0] = smooth_frame[1] = smooth_colour[0] = smooth_colour[1] = 0;
  smooth_w = smooth_h = 0;
}

/* The window has no smooth edges and cannot get them, so draw into a
   buffer of our own that does. ES 3 copies several samples only between equal places and
   equal pixel formats, so a second buffer lies between it and the window. That one alone,
   smaller than the viewport, is the lowest quality.
   Leaves the one to draw into bound; 0: draw on the window. */
static int smooth_begin(int w, int h)
{
  GLenum full = 0;
  int i, many = quality[is_full] == FULL_QUALITY;
  if (smooth_state < 0 || vao_state <= 0) return 0;      /* the vertex-array probe has found ES 3 */
  if (smooth_state == 0 && (!p_glGenFramebuffers || !p_glBindFramebuffer || !p_glDeleteFramebuffers ||
      !p_glGenRenderbuffers || !p_glBindRenderbuffer || !p_glDeleteRenderbuffers || !p_glRenderbufferStorageMultisample ||
      !p_glFramebufferRenderbuffer || !p_glCheckFramebufferStatus || !p_glBlitFramebuffer)) {
    smooth_state = -1;
    ihu_log(L"[jelly] no multisampled framebuffer; plain edges");
    return 0;
  }
  if (!many && quality[is_full] != SMALL_PICTURE) {
    if (smooth_frame[1]) smooth_drop();                  /* give the memory back */
    return 0;
  }
  if (smooth_w == w && smooth_h == h && smooth_many == many) {
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, smooth_frame[!many]);
    return 1;
  }
  smooth_drop();
  p_glGenRenderbuffers(2, smooth_colour);
  p_glGenFramebuffers(2, smooth_frame);
  for (i = 1; i >= !many; i--) {
    p_glBindRenderbuffer(GL_RENDERBUFFER_, smooth_colour[i]);
    p_glRenderbufferStorageMultisample(GL_RENDERBUFFER_, i ? 0 : 4, GL_RGBA8_, w, h);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, smooth_frame[i]);
    p_glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_RENDERBUFFER_, smooth_colour[i]);
    full = p_glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER_);
    if (full != GL_FRAMEBUFFER_COMPLETE_) break;
  }
  smooth_state = full == GL_FRAMEBUFFER_COMPLETE_ ? 1 : -1;
  smooth_w = w; smooth_h = h; smooth_many = many;
  ihu_log(L"[jelly] framebuffer with %d samples, %d x %d: status %x", many ? 4 : 1, w, h, full);
  return smooth_state > 0;
}

static GLuint make_shader(GLenum kind, const char *text)
{
  static const char *const define[LOOKS] = { "#define LOOK 0\n", "#define LOOK 1\n", "#define LOOK 2\n", "#define LOOK 3\n" };
  const char *parts[2] = { define[look], text };
  GLint ok = 0;
  GLuint s = p_glCreateShader(kind);
  p_glShaderSource(s, 2, parts, 0);
  p_glCompileShader(s);
  p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (ok) return s;
  ihu_log(L"[jelly] shader %x does not compile", kind);
  p_glDeleteShader(s);
  return 0;
}

static int make_program(Program *p, const char *vertex, const char *fragment)
{
  static const char *const uniform_names[UNIFORMS] = { "u_lens", "u_lean", "u_body", "u_poke", "u_push" };
  GLuint v = make_shader(GL_VERTEX_SHADER, vertex);
  GLuint f = make_shader(GL_FRAGMENT_SHADER, fragment);
  GLint ok = 0;
  int i;
  GLuint id;
  if (!v || !f) {                            /* the name 0 is ignored */
    p_glDeleteShader(v);
    p_glDeleteShader(f);
    return 0;
  }
  id = p_glCreateProgram();
  p_glAttachShader(id, v);
  p_glAttachShader(id, f);
  p_glBindAttribLocation(id, 0, "a_pos");
  p_glBindAttribLocation(id, 1, "a_normal");
  p_glLinkProgram(id);
  p_glGetProgramiv(id, GL_LINK_STATUS, &ok);
  p_glDeleteShader(v);                       /* the program keeps what it needs of them */
  p_glDeleteShader(f);
  if (!ok) {                                 /* never kept: a program with a name counts as ready */
    ihu_log(L"[jelly] the program does not link");
    p_glDeleteProgram(id);
    return 0;
  }
  p->id = id;
  for (i = 0; i < UNIFORMS; i++) p->at[i] = p_glGetUniformLocation(p->id, uniform_names[i]);
  return 1;
}

static int make_look(void)
{
  if (bodies[look].id) return 1;
  if (refused[look]) return 0;
  if ((grounds[look].id || make_program(&grounds[look], ground_vertex, ground_fragment)) &&
      make_program(&bodies[look], body_vertex, body_fragment)) return 1;
  refused[look] = 1;
  return 0;
}

/* Leaves its buffers bound; jelly_draw puts Qt's back. */
static int set_up(void)
{
  if (!make_look()) return -1;
  p_glGenBuffers(1, &vertex_buffer);
  p_glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer);
  p_glBufferData(GL_ARRAY_BUFFER, sizeof(jelly_vertices), jelly_vertices, GL_STATIC_DRAW);
  p_glGenBuffers(1, &index_buffer);
  p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer);
  p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(jelly_indices), jelly_indices, GL_STATIC_DRAW);
  return 1;
}

static void use(const Program *p)
{
  const GLfloat values[UNIFORMS][4] = {
    { lens_x, lens_y, quality[is_full] >= FEW_BUBBLES ? 0.0f : 1.0f, 0 },
    { lean_x.at, lean_z.at, wave_x.at, wave_z.at },
    { stretch.at, bulge.at, twist.at, (float)moving * 0.001f },
    { poke_x, poke_y, poke_z, poke.at },
    { push_x, push_y, push_z, 0 } };
  int i;
  p_glUseProgram(p->id);
  for (i = 0; i < UNIFORMS; i++) if (p->at[i] >= 0) p_glUniform4fv(p->at[i], 1, values[i]);
}

/* Qt's afterRendering signal. Put back every piece of GL state this changes. */
static void jelly_draw(void)
{
  static const GLenum switches[] = { GL_BLEND, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_STENCIL_TEST };
  GLint view[4], old_program, old_buffer, old_elements, old_vao = 0, old_cull, old_front, old_draw = 0, old_read = 0, old_render = 0;
  GLboolean old_switches[5];
  AttribState old_attribs[ATTRIBS];
  int i, first, use_vao = vao_state > 0, vao_first, smooth, bottom, w = view_w, h = view_h, timed = 0;
  DWORD began = 0;
  if (gl_state < 0 || !visible || view_w <= 0 || view_h <= 0) return;
  vao_first = use_vao && !vao_reported;

  p_glGetIntegerv(GL_VIEWPORT, view);
  bottom = view[1] + view[3] - view_y - view_h;
  p_glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
  p_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_buffer);
  if (use_vao) p_glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
  p_glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &old_elements);
  p_glGetIntegerv(GL_CULL_FACE_MODE, &old_cull);
  p_glGetIntegerv(GL_FRONT_FACE, &old_front);
  if (use_vao) {
    p_glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_, &old_draw);
    p_glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_, &old_read);
    p_glGetIntegerv(GL_RENDERBUFFER_BINDING_, &old_render);
  }
  for (i = 0; i < ATTRIBS; i++) {
    AttribState *a = &old_attribs[i];
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a->enabled);
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a->size);
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a->stride);
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a->type);
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a->normalized);
    p_glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &a->buffer);
    p_glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_POINTER, &a->pointer);
  }
  for (i = 0; i < 5; i++) {
    old_switches[i] = p_glIsEnabled(switches[i]);
    if (old_switches[i]) p_glDisable(switches[i]);
  }

  first = gl_state == 0;
  if (first) {
    gl_state = set_up();
    if (gl_state < 0) {
      status(L"GLES 2 shader failed; static fallback");
      tile_set("nativeReady", 0);
    }
  }
  if (gl_state > 0 && !make_look()) {        /* a look that this driver refuses: the next one that it takes */
    ihu_log(L"[jelly] look %d does not work here", look);
    do look = (look + 1) % LOOKS; while (look && !make_look());     /* the jelly drew already, or nothing would be ready */
    tile_set("look", look);
  }
  if (gl_state > 0) {
    if (first) log_graphics();
    if (use_vao) p_glBindVertexArray(vertex_array);
    else bind_mesh();
    if (quality[is_full] == SMALL_PICTURE) { w = view_w * 2 / 3; h = view_h * 2 / 3; }
    smooth = smooth_begin(w, h);
    if (!smooth) {
      if (use_vao) p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, (GLuint)old_draw);
      p_glViewport(view_x, bottom, view_w, view_h);
    } else p_glViewport(0, 0, w, h);
    if (time_next && !first && !vao_first) {   /* one frame, alone: what the swap would hide */
      time_next = 0;
      timed = 1;
      p_glFinish();
      began = GetTickCount();
    }
    use(&grounds[look]);
    p_glDrawArrays(GL_TRIANGLE_STRIP, JELLY_VERTEX_COUNT, 4);
    p_glEnable(GL_CULL_FACE);
    p_glCullFace(GL_BACK);
    p_glFrontFace(GL_CCW);
    use(&bodies[look]);
    p_glDrawElements(GL_TRIANGLES, JELLY_TRIANGLE_COUNT * 3, GL_UNSIGNED_SHORT, (const void *)0);
    if (smooth) {
      if (smooth_many) {
        p_glBindFramebuffer(GL_READ_FRAMEBUFFER_, smooth_frame[0]);
        p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, smooth_frame[1]);
        p_glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BIT, GL_NEAREST);
      }
      p_glBindFramebuffer(GL_READ_FRAMEBUFFER_, smooth_frame[1]);
      p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, (GLuint)old_draw);
      p_glBlitFramebuffer(0, 0, w, h, view_x, bottom, view_x + view_w, bottom + view_h, GL_COLOR_BIT,
                          w == view_w ? GL_NEAREST : GL_LINEAR);
      if (!smooth_reported) {                /* a driver may refuse */
        GLenum error = p_glGetError();
        smooth_reported = 1;
        ihu_log(L"[jelly] smooth edges copied to the window, OpenGL error %u", error);
        if (error) smooth_state = -1;
      }
    }
    if (timed) {
      p_glFinish();
      ihu_log(L"[jelly] timed: quality %d, look %d, %d x %d: one frame takes %u ms to draw",
              quality[is_full], look, w, h, GetTickCount() - began);
    }
    draws++;
    if (first) {
      GLenum error = p_glGetError();
      ihu_log(L"[jelly] first draw: %d triangles, two calls, window %d x %d, OpenGL error %u",
              JELLY_TRIANGLE_COUNT, view[2], view[3], error);
      tile_set("nativeReady", 1);
      status(L"Drag it, poke it, let go");
    }
  }

  /* Bind Qt's old VAO before replaying its attribute state. The pointer call
     captures the currently bound VBO, so restore that binding first too. */
  if (use_vao) p_glBindVertexArray((GLuint)old_vao);
  for (i = 0; i < ATTRIBS; i++) {
    const AttribState *a = &old_attribs[i];
    p_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)a->buffer);
    p_glVertexAttribPointer(i, a->size, (GLenum)a->type, (GLboolean)a->normalized, a->stride, a->pointer);
    if (a->enabled) p_glEnableVertexAttribArray(i);
    else p_glDisableVertexAttribArray(i);
  }
  p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)old_elements);
  p_glCullFace((GLenum)old_cull);
  p_glFrontFace((GLenum)old_front);
  if (use_vao) {
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, (GLuint)old_draw);
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER_, (GLuint)old_read);
    p_glBindRenderbuffer(GL_RENDERBUFFER_, (GLuint)old_render);
    if (smooth_state < 0 && smooth_frame[1]) smooth_drop();
  }
  for (i = 0; i < 5; i++) {
    if (old_switches[i]) p_glEnable(switches[i]);
    else p_glDisable(switches[i]);
  }
  p_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)old_buffer);
  p_glUseProgram((GLuint)old_program);
  p_glViewport(view[0], view[1], view[2], view[3]);
  if (vao_first) {
    GLenum error = p_glGetError();
    vao_reported = 1;
    ihu_log(L"[jelly] ES 3 vertex-array draw and restore, OpenGL error %u", error);
    if (error) {
      vao_state = -1;
      ihu_log(L"[jelly] ES 3 vertex-array draw or restore failed; using ES 2 restore");
    }
  }
  if (use_vao && vao_state < 0) {
    p_glDeleteVertexArrays(1, &vertex_array);
    vertex_array = 0;
  }
  if (first && gl_state > 0) vao_set_up();
}

/* hz: how fast it swings by itself; damping: 1 would stop it without a swing. */
static float spring(Spring *s, float hz, float damping, float push, float limit)
{
  const float dt = 0.004f;
  float w = 6.2832f * hz;
  float a = (s->target - s->at) * w * w - 2.0f * damping * w * s->speed + push;
  s->speed += a * dt;
  s->at += s->speed * dt;
  if (s->at > limit) { s->at = limit; if (s->speed > 0) s->speed = 0; }
  if (s->at < -limit) { s->at = -limit; if (s->speed < 0) s->speed = 0; }
  return a;
}

static void advance(DWORD now)
{
  DWORD elapsed = now - last_tick;
  last_tick = now;
  if (!visible) return;
  if (elapsed > 50) elapsed = 50;            /* a stalled frame must not make it leap */
  moving = (moving + elapsed) % 3600000;
  /* Equal steps, so that it wobbles alike at any frame rate. */
  for (owed += elapsed; owed >= 4; owed -= 4) {
    float hold = dragging ? 0.45f : 0.075f;
    float ax = spring(&lean_x, dragging ? 3.2f : 2.1f, hold, 0.0f, 0.62f);
    float az = spring(&lean_z, dragging ? 3.2f : 2.25f, hold, 0.0f, 0.40f);
    float as = spring(&stretch, 3.7f, dragging ? 0.40f : 0.085f, 0.0f, 0.34f);
    /* The upper half is late whenever the body changes its speed. */
    spring(&wave_x, 5.9f, 0.07f, ax * 0.42f, 0.13f);
    spring(&wave_z, 6.1f, 0.07f, az * 0.42f, 0.13f);
    spring(&bulge, 5.2f, 0.08f, as * -0.30f, 0.12f);
    spring(&twist, 3.3f, 0.08f, 0.0f, 0.45f);
    spring(&poke, 4.6f, dragging ? 0.50f : 0.16f, 0.0f, 0.34f);
  }
}

/* After every change the first report is of a mixture, so it does not count. */
static void measure_anew(void)
{
  unsettled = 1;
  slow_reports = 0;
  time_next = 0;
}

static void set_quality(int q)
{
  quality[is_full] = q;
  tile_set("quality", q);
  measure_anew();
}

static void judge(unsigned fps)
{
  int next = quality[is_full] + 1;
  if (unsettled) { unsettled = 0; time_next = 1; return; }
  if (quality_fixed[is_full]) return;
  if (fps >= FPS_ENOUGH) { slow_reports = 0; return; }
  if (++slow_reports < SLOW_REPORTS) return;
  if (quality[is_full] == FULL_QUALITY) fps_before[is_full] = fps;
  if (next == PLAIN_EDGES && smooth_state <= 0) next++;  /* they are plain already */
  if (next == FEW_BUBBLES && look != 0) next++;          /* only the jelly has bubbles */
  if (next == SMALL_PICTURE && smooth_state <= 0) next++;
  if (next < QUALITIES) {
    ihu_log(L"[jelly] %u fps is too slow: %s goes from quality %d to %d", fps, is_full ? L"full screen" : L"tile", quality[is_full], next);
    set_quality(next);
    return;
  }
  quality_fixed[is_full] = 1;
  if (fps * 100 < fps_before[is_full] * 115) {           /* nothing gained: something else is slow */
    ihu_log(L"[jelly] %u fps after %u: drawing is not what takes the time, back to full quality", fps, fps_before[is_full]);
    set_quality(FULL_QUALITY);
  } else ihu_log(L"[jelly] %u fps after %u at the lowest quality; nothing is left to leave out", fps, fps_before[is_full]);
}

static void report(DWORD now)
{
  DWORD elapsed = now - fps_at;
  if (elapsed < 1000) return;
  unsigned fps = (unsigned)((frames * 1000) / elapsed);
  tile_set("fps", (int)fps);
  ihu_log(L"[jelly] fps %u, frames %u, draws %u, quality %d, look %d, %s", fps, frames, draws, quality[is_full], look, is_full ? L"full screen" : L"tile");
  frames = draws = 0;
  fps_at = now;
  judge(fps);
}

static void forget_programs(void)
{
  int i;
  for (i = 0; i < LOOKS; i++) grounds[i].id = bodies[i].id = 0, refused[i] = 0;
}

static void show(int on)
{
  visible = on;
  if (on) {
    if (gl_state > 0 && bodies[look].id && !p_glIsProgram(bodies[look].id)) {
      gl_state = 0;
      forget_programs();
      vertex_array = vertex_buffer = index_buffer = 0;
      vao_state = vao_reported = 0;
      smooth_frame[0] = smooth_frame[1] = smooth_colour[0] = smooth_colour[1] = 0;
      smooth_state = smooth_w = smooth_h = smooth_many = smooth_reported = 0;
      tile_set("nativeReady", 0);
      status(L"GLES 2 context lost; creating a new program");
      ihu_log(L"[jelly] GLES program is no longer valid; rebuilding");
    }
    DWORD now = GetTickCount();
    last_tick = fps_at = now;
    last_draw = now - 16;
    frames = draws = 0;
    measure_anew();
    owed = 0;
    if (gl_state >= 0) {
      if (!fast_on) { tile_fast(1); fast_on = 1; }
      tile_redraw();
    }
  } else {
    dragging = 0;
    lean_x.target = lean_z.target = stretch.target = twist.target = poke.target = 0.0f;
    if (fast_on) { tile_fast(0); fast_on = 0; }
  }
}

/* Where the ray through a point of the viewport meets the resting jelly, taken for an
   ellipsoid. Also sets the way the finger pushes. 0: it goes past. */
static int touch_body(float nx, float ny)
{
  const float ey = 2.6f, ez = 5.6f, middle = 0.46f, flat = 1.45f;
  float dx = nx / lens_x, u = -ny / lens_y;
  float dy = -0.3628f + 0.9319f * u, dz = -0.9319f - 0.3628f * u;
  float a = dx * dx + dy * dy * flat * flat + dz * dz;
  float b = (ey - middle) * flat * dy * flat + ez * dz;
  float c = (ey - middle) * (ey - middle) * flat * flat + ez * ez - 1.0f;
  float under = b * b - a * c, t, size;
  if (under < 0.0f) return 0;
  t = (-b - __builtin_sqrtf(under)) / a;
  poke_x = dx * t;
  poke_y = clampf(ey + dy * t, 0.15f, 1.1f);
  poke_z = ez + dz * t;
  size = __builtin_sqrtf(dx * dx + dy * dy + dz * dz);
  push_x = dx / size; push_y = dy / size; push_z = dz / size;
  return 1;
}

/* main.qml's nextLook signal: the same body in another finish. */
void jelly_look(void)
{
  if (gl_state <= 0 || !visible) return;
  do look = (look + 1) % LOOKS; while (look && refused[look]);
  tile_set("look", look);
  measure_anew();
  ihu_log(L"[jelly] look %d", look);
  tile_redraw();
}

/* main.qml's touched signal; coordinates are absolute screen pixels. */
void jelly_touch(int action, int x, int y)
{
  float nx, ny;
  if (gl_state < 0 || !visible || view_w <= 0 || view_h <= 0) return;
  nx = (float)(x - view_x) * 2.0f / (float)view_w - 1.0f;
  ny = (float)(y - view_y) * 2.0f / (float)view_h - 1.0f;
  if (action == 1) {
    if (nx < -1.0f || nx > 1.0f || ny < -1.0f || ny > 1.0f) return;
    dragging = 1;
    press_x = nx; press_y = ny;
    base_x = lean_x.at; base_s = stretch.at;
    lean_x.target = lean_x.at; stretch.target = stretch.at;
    grip = 0.0f;
    if (touch_body(nx, ny)) {
      grip = poke_x;                         /* a grip at the side turns it, too */
      poke.at = 0.0f;
      poke.speed = 1.5f;
      poke.target = 0.20f;
      lean_z.target = -0.05f;
      lean_z.speed -= 0.9f;
      lean_x.speed -= poke_x * 0.9f;
      stretch.speed -= 0.7f;
    }
    ihu_log(L"[jelly] press %d,%d", x, y);
  } else if (action == 2 && dragging) {
    /* 5.7: from the eye to the front of the jelly */
    float dx = (nx - press_x) * 5.7f / lens_x, dy = (ny - press_y) * 5.7f / lens_y;
    lean_x.target = clampf(base_x + dx * 0.85f, -0.55f, 0.55f);
    stretch.target = clampf(base_s - dy * 0.35f, -0.26f, 0.26f);
    twist.target = clampf(grip * dy * 0.35f, -0.35f, 0.35f);
  } else if (action == 0 && dragging) {
    dragging = 0;
    lean_x.target = lean_z.target = stretch.target = twist.target = poke.target = 0.0f;
    ihu_log(L"[jelly] release deformation %d", (int)(lean_x.at * 1000.0f));
  }
}

/* ---- the kit's moments (tile.h) ---- */
void on_start(void)
{
  static const Spring still = { 0 };
  lean_x = lean_z = wave_x = wave_z = stretch = bulge = twist = poke = still;
  push_z = -1.0f;
  for (is_full = 1; is_full >= 0; is_full--) quality[is_full] = quality_fixed[is_full] = 0;
  is_full = 0;
  tile_set("quality", 0);
  look = 0;
  moving = 0;
  tile_set("look", 0);
  lean_x.speed = 4.2f; lean_z.speed = -1.2f; stretch.speed = -2.6f; twist.speed = 1.6f;   /* just put down */
  dragging = 0;
  forget_programs();
  vertex_array = vertex_buffer = index_buffer = 0;
  vao_state = vao_reported = 0;
  smooth_frame[0] = smooth_frame[1] = smooth_colour[0] = smooth_colour[1] = 0;
  smooth_state = smooth_w = smooth_h = smooth_many = smooth_reported = 0;
  gl_state = jelly_load() ? 0 : -1;
  if (gl_state < 0 && fast_on) { tile_fast(0); fast_on = 0; }
  tile_set("triangles", JELLY_TRIANGLE_COUNT);
  tile_set("nativeReady", 0);
  tile_set("fps", 0);
  status(gl_state < 0 ? L"GLES 2 unavailable; static fallback" : L"GLES 2 loaded; first draw pending");
  ihu_log(L"[jelly] start: %d triangles, two draw calls, no textures or depth buffer", JELLY_TRIANGLE_COUNT);
  last_tick = fps_at = GetTickCount();
  if (tile_shown()) show(1);
}

void on_draw(void) { jelly_draw(); }
void on_frame(void) { if (visible && gl_state > 0) frames++; }
void on_fast(void)
{
  DWORD now;
  if (!visible || gl_state < 0) return;
  now = GetTickCount();
  advance(now);
  if ((DWORD)(now - last_draw) >= 15) { last_draw = now; tile_redraw(); }
}
void on_beat(void) { if (visible && gl_state > 0) report(GetTickCount()); }
void on_placed(const TilePlace *p)
{
  int top = p->state == TILE_FULL ? 92 : 76;
  int bottom = p->state == TILE_FULL ? 104 : 88;
  is_full = p->state == TILE_FULL;
  tile_set("quality", quality[is_full]);
  measure_anew();
  view_x = p->x; view_y = p->y + top; view_w = p->w;
  view_h = p->h - top - bottom;
  if (view_h < 0) view_h = 0;
  if (view_w > 0 && view_h > 0) {            /* the leaning jelly fits */
    float aspect = (float)view_w / (float)view_h;
    lens_y = 4.3f * aspect;
    if (lens_y > 6.0f) lens_y = 6.0f;
    lens_x = lens_y / aspect;
  }
  ihu_log(L"[jelly] viewport %d,%d %d x %d", view_x, view_y, view_w, view_h);
  if (gl_state >= 0 && visible && view_w > 0 && view_h > 0) tile_redraw();
}
void on_shown(int shown) { show(shown); }
void on_end(void) { show(0); }
