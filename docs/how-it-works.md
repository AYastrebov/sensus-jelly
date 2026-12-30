# How the jelly is made

Everything needed to make this effect again, here or with another engine: the shape, the springs, the bending, the shaders, the edges, and what made it look good.
The numbers are those of 0.1.0. The code is the authority: `tools/gen_mesh.py`, `host/jelly.c`, `host/shaders.h`.

**What is known and what is not:** all of it was tuned by eye and tested on a PC, in a simulator and in an emulation of the head unit. No car has run it. The speed on a head unit is unknown.

## The idea

Three things make jelly out of a mesh, in this order of effect:

1. **It is fixed at the foot and late at the top.** A body that moves as a whole is a ball on a spring. Here every movement is 0 at the floor and grows with the height.
2. **Light goes through it.** Dark and saturated where the way through is long, bright where it is short, with bubbles inside.
3. **Sharp reflections that slide.** Wet things mirror a studio. When the body bends, the reflections run over it, and that shows the movement more than the outline does.

This is not a simulation of soft matter: no particles, no volume mesh, no collisions. Eight damped springs give eight numbers, and the vertex shader turns these into a bent body. That costs the processor next to nothing.

```
touch ─> targets of the springs ─> 8 springs, 250 steps a second (CPU) ─> 5 uniforms
      ─> vertex shader: bend(), new normals ─> fragment shader: the finish
      ─> framebuffer with 4 samples ─> window
```

## The shape

`tools/gen_mesh.py` writes `host/mesh.h`; nothing is modelled by hand.

- An outline of radius and height is turned around the y axis: a rounded foot (radius 0.10), a side that narrows from 0.998 to 0.84 with a slight belly, a wide shoulder (a quarter ellipse, 0.41 by 0.45), and a dimple of 0.035 on top.
  It is about 1 in radius and 1.1 high. The foot must be rounded: the dark line where it meets the floor comes from there.
- **Flutes:** 12 lobes. The radius is multiplied by `1 + 0.13 * fade * (lobe - 0.72)` with `lobe = sqrt(cos²(6 * angle) + 0.04)`: round outside, a crease between. The 0.04 keeps the crease from being a sharp edge. `fade` lets them end towards the top.
  The flutes matter for the look: each one has its own highlight and its own light and dark side.
- 120 points around, 38 rows. Normals are computed from the formula, not from the triangles, so they are smooth.
- **No depth buffer:** the camera never moves, so the triangles are sorted far to near once, by the generator, and drawn in this order with back faces culled. Those that can never face the camera are left out (6792 remain).
  The order still holds when the body leans by 0.6; for a camera that moves or a body that folds you need a depth buffer.
- Positions are normalized shorts (32767 = 2.0), normals normalized bytes: 12 bytes a vertex, uploaded once.

## The physics

Each spring is a damped oscillator with a target, integrated by semi-implicit Euler in fixed steps of 4 ms:

```
w = 2 pi hz
a = (target - at) * w² - 2 * damping * w * speed + push
speed += a * dt;  at += speed * dt;  clamp at to ±limit and stop there
```

Steps are fixed so that it wobbles alike at any frame rate; what is left of a frame's time is kept for the next one. At most 50 ms are made up for: a stalled picture must not make it leap.

| Spring | Moves | Free: Hz, damping | Held: Hz, damping | Limit |
|---|---|---|---|---|
| `lean_x` | the body bends sideways | 2.1, 0.075 | 3.2, 0.45 | 0.62 |
| `lean_z` | bends to and from you | 2.25, 0.075 | 3.2, 0.45 | 0.40 |
| `stretch` | taller or flatter | 3.7, 0.085 | 3.7, 0.40 | 0.34 |
| `wave_x`, `wave_z` | the top swings against the middle | 5.9 and 6.1, 0.07 | the same | 0.13 |
| `bulge` | the middle gets wider | 5.2, 0.08 | the same | 0.12 |
| `twist` | the top turns | 3.3, 0.08 | the same | 0.45 |
| `poke` | the dent under the finger | 4.6, 0.16 | 4.6, 0.50 | 0.34 |

Why these values:

- **About 2 Hz with a damping of 0.075** is the heart of it. Each swing keeps about 62 % of the one before, and it is at rest after about 3 seconds. Faster looks like rubber, slower like a balloon, more damping like dough.
- **No two frequencies are equal**, and none is a simple multiple of another, so the movements drift apart and it never looks like one animation played back.
- **Secondary motion:** `wave` is pushed by 0.42 times the acceleration of `lean`, and `bulge` by -0.30 times that of `stretch`. Nobody touches them directly. They come late, are small, and are most of what looks alive.
- **Held is stiffer and well damped,** so that it follows the finger. Letting go only changes the targets to 0 and the damping back; position and speed go on, which gives the release its snap.

### Touch

One finger. The ray through the touched point is cut with an ellipsoid around the resting body (`touch_body()`; its square root is the processor's own, there is no maths library).

- **Press:** the dent starts at that point with a speed of 1.5 towards a depth of 0.20, along the ray. The body also gets a small push away (`lean_z` -0.9, `lean_x` -0.9 times the place, `stretch` -0.7), so that a short tap already makes it wobble.
- **Drag sideways:** the target of `lean_x` is 0.85 times the way of the finger in the world, up to 0.55. **Up and down:** `stretch`, 0.35 times, up to 0.26. If you hold it at the side, up and down also twists it.
- **At the start** the springs get a speed, as if the jelly had just been put down: the first thing you see is that it moves.

## The bending (vertex shader, `bend()`)

With `h` the height from 0 to 1:

| Part | Formula | Note |
|---|---|---|
| Lean | `lean * h²(1.5 - 0.5h)` | a rod fixed at one end; its slope at the floor is 0 |
| Wave | `wave * h²(3.2 - 4.2h)` | the second mode: the middle goes one way and the top the other |
| Stretch | `y * (1 + s)`, `xz / sqrt(1 + s)` | **keeps the volume.** Without it, it looks like scaling, not like jelly. The narrowing starts from 0 at the foot |
| Bulge | `xz * (1 + b * 4h(1 - h))` | |
| Twist | turns by `twist * h²(1.5 - 0.5h)` | |
| Sinking | `y -= 0.35 * lean² * h + 0.30 * dot(lean, xz) * ...` | a leaning body gets lower, and its top tilts to the side it leans to |
| Dent | `push * depth * exp(-6 * distance²)` | distance on the unbent body, so the dent stays where the finger took hold |

**Normals:** the shader bends the point and two neighbours 0.02 away along the skin, and takes the cross product. It costs three calls of `bend()`, and is right for any sum of movements; wrong normals would make the reflections stick, and all would be lost.
The length of that cross product, compared with 0.02², is how much the skin is stretched there. The stress map shows it, for nothing.

## The camera and the light

- At (0, 2.6, 5.6), looking 21 degrees down. High enough to see the top, low enough for the flutes. The lens is narrow, so there is little perspective: things look bigger and more precious that way.
- There are **no lamps in the scene**. The light is a made-up studio, a function `room(direction)`: pale above, dark at the horizon, pale below, with four softboxes (a large one upper left, a wide one above, two narrow strips at the sides) and a black card.
  The dark parts matter as much as the lights: a reflection needs contrast. Booboink draws such a studio into a texture; here it is a few `smoothstep`s, so there is no texture at all.
- **Backdrop** (`ground_fragment`, one rectangle): the page's colour `#101820` with a glow behind the body in the colour of the finish. It has to be back at the page's colour before the edge of the viewport, or you see a box.
- **Floor:** a soft shadow to the lower right that follows the lean, a darker one close to the foot, and for the gel a red spot inside the shadow, the light that came through. This spot does a lot for the glassiness.
- A noise of less than one step of 8 bits (`grain()`) hides the bands in the dark glow.

Colours are display values (no gamma, no tone mapping), as in the originals: what you type is what you see.

## The finishes (fragment shader)

`face` is `dot(normal, view)`: 1 where you look straight at the skin, 0 at the outline. Each finish is a program of its own (`#define LOOK n`), compiled when it is first wanted.

**0, jelly**

1. Refract the view ray (0.735, so an index of about 1.36) and measure the way through the body, taking it for an ellipsoid (`way()`).
2. **Absorption:** `exp(-(0.69, 5.4, 5.5) * path)`. Red passes, green and blue are eaten. **These three numbers are the flavour.** This, and not a red paint, is what gives the deep dark red in the middle and the bright one at the rim.
3. **Light from behind:** where the refracted ray points up and to the left, add up to 1.25 of the light: the side away from the window glows. Plus a warm red where the body is thin.
4. **Bubbles:** `pockets()` puts at most one in each cell of a grid, at a random place and size, only in a third of the cells, each with a rim lit on one side and a glint. Two layers are shifted by different amounts along the refracted ray, so they slide against each other: that is what puts them *inside*.
   They fade out towards the outline, where they would be squeezed.
5. **Wet:** the square of `room()` along the reflected ray, so only the bright boxes stay; two sharp glints; and a pale rim, `pow(1 - face, 3.6)`.

**1, soap bubble:** a thin film. Its thickness goes from 720 nm at the foot to about 360 on top, as a real one drains, with slow eddies. The colour is the interference `0.5 - 0.5 cos(2 pi * way / (650, 530, 445 nm))`, `way` depending on `face`. The base is almost black: soap needs a dark ground.

**2, liquid metal:** `room()` only, almost without blur, with ripples on the normal (0.022) that flow, and the studio slowly turning. The black card makes it chrome.

**3, stress map:** pale where nothing is stretched, blue where the skin is pressed together, yellow to red where it is pulled, with lines of equal strain.

All of them get darker towards the foot (0.42 at the floor), as less light gets there. It ties the body to the floor.

## Smooth edges

The unit's window has no multisampling and an app cannot ask for it. On ES 3 the scene is drawn into a framebuffer with 4 samples, copied to a plain one of the same size, and from there to the window. The step between is needed: ES 3 copies several samples only between
equal rectangles and equal pixel formats, and otherwise gives `GL_INVALID_OPERATION`. On ES 2 the edges stay plain.

Tried and dropped: fading the outline by `face² / fwidth(face²)`. It needs no buffer, but the outline of a mesh is not where the smooth normal turns away, so there were still steps, and holes in the creases.

## Fitting into Qt

It is drawn in the kit's `on_draw` moment, after Qt's own scene, on Qt's thread and in Qt's OpenGL context. Every setting it touches is read before and put back after: both vertex attributes with pointer and buffer, program, viewport, array and index buffer, cull mode, front face,
five switches, and on ES 3 the vertex array, the framebuffers and the renderbuffer. Forgetting one breaks Qt's next frame. The simulator compares them all, every frame.

## When it is too slow

After two reports in a row of less than 40 frames a second it leaves out more; the tile and the full screen each have their own step, until the next start.

| Quality | Left out |
|---|---|
| 0 | nothing |
| 1 | the smooth edges |
| 2 | the second layer of bubbles too (jelly only) |
| 3 | resolution too: two thirds in each direction, stretched to the window (ES 3 only) |

If all this gains less than 15 %, drawing is not the slow part, and it goes back to 0 for good. In the log, `fps` comes every second, and `timed: ... one frame takes N ms to draw` once after each change: it waits for the graphics chip before and after, so it shows the room left under
the 16 ms of 60 frames a second. The buffers for the smooth edges take about 10 MB at full screen.

## What to change for what

| To get | Change |
|---|---|
| Another flavour | the three numbers of the absorption, the two colours added after it in `finish()` of look 0, and `GLOW` and `CAST` in `ground_fragment`. Lime: about `(4.5, 0.7, 5.0)` as a start, not tried |
| Clearer or denser gel | all three numbers of the absorption together |
| Softer jelly | a lower Hz for `lean` and `stretch`, higher limits |
| A longer wobble | a lower damping when free (0.075 in `advance()`) |
| More life without more swing | the 0.42 and -0.30 of the secondary motion |
| More, fewer, larger bubbles | 0.66 in `pockets()` (more cells empty when higher); the 8.5 and 14.0 (cells per unit) |
| Another shape | `outline` and `LOBES` in `tools/gen_mesh.py`, then run it. Keep it standing on y = 0. If it gets much larger or taller, adapt the ellipsoids in `way()` and `touch_body()`, the 1.1 in `bend()`, and the lens in `on_placed()` |

After a change: `make test`, and `make shots` for pictures to look at. **Look at them enlarged, in motion and at rest, and at every finish**: most faults here were seen, not found by a test.

## What did not look good, and why

- **A ball of 256 triangles, lit at the corners:** the outline had edges, and light at the corners alone gives no highlight.
- **Moving the whole body:** no foot, so no jelly.
- **A pudding on a white plate, in green:** the plate was brighter than the jelly and took the eye. A dark stage with a glow of its own colour made the body the light in the picture.
- **Paint plus a highlight:** looks like plastic. The change came with absorption along the way through.
- **A pale rim that is too strong, or too short a way at the top:** turned the top into flat salmon. The way is now at least half of its length at the outline, and the rim is 0.26.
- **Light on the floor that reached the edge of the viewport:** cut off in a straight line.

## What was used

| For | What |
|---|---|
| The springs' values as a start, the four finishes | [Booboink](https://github.com/SlimeCodex/Booboink) by SlimeCodex, MIT: `physics.js`, `shaders.js`, `finishes.js`. Rewritten for ES 2 without three.js and textures; no model or picture of it is used. See `THIRD-PARTY.md` |
| The view program, build, simulator | [sensus-kit](https://github.com/AYastrebov/sensus-kit), with the [OpenIHU SDK](https://github.com/x119/OpenIHU); clang and lld |
| Graphics | OpenGL ES 2 (GLSL ES 1.00) with `OES_standard_derivatives` if it is there; from ES 3 the vertex array, the multisampled framebuffer and `glBlitFramebuffer` |
| The page | QtQuick 2.0 for the unit's Qt 5.1 |
| The mesh | Python 3, nothing else |
| Tests and pictures | the real ARM program in the simulator on Unicorn, with the PC's OpenGL ES; the page in PySide6 |

Known techniques behind it: the bending modes of a rod fixed at one end, the Beer-Lambert law for the absorption, Schlick-like powers for the rim, and thin-film interference for the soap.
