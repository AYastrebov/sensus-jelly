# Changes

Each version says what it was tried on: a car with its IHU version, or the simulator only.

## 0.1.1-beta, 2026-12-27

- A look that the unit's graphics driver refuses is left out, and the looks after it are still reached. Before, a program that did not link counted as ready, and a refused look sent it back to the jelly for good.
- A touch that the unit takes away lets go of the jelly.
- Simulator only: no car has run it.

## 0.1.0-beta, 2026-12-27

- The first version: a jelly that bends, stretches, twists, dents and swings, in four looks (jelly, soap bubble, liquid metal, stress map).
- Smooth edges where the unit has OpenGL ES 3. If it is too slow, it leaves out more, step by step, and its log says how long a frame takes.
- Simulator only: no car has run it, and its speed on a unit is unknown.
