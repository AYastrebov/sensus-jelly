#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generate the fluted moulded jelly used by host/jelly.c.

This is a development-time generator, not part of the app package. The jelly stands
on y = 0. Triangles that can never face the fixed camera are left out, and the rest
are sorted far to near once, here: so the host needs neither a depth buffer nor a
sort of its own.
"""
import math
from pathlib import Path

LOBES, PER_LOBE = 12, 10
AROUND = LOBES * PER_LOBE
SCALE = 2.0                         # positions are shorts, 32767 = 2.0; the shader multiplies
EYE = (0.0, 2.6, 5.6)               # the same camera as in host/shaders.h and touch_body() in host/jelly.c
ROOT = Path(__file__).resolve().parents[1]

# the outline, bottom to top: (radius, height)
outline = []
for i in range(7):                  # rounded foot
    a = math.radians(-75 + 85 * i / 6)
    outline.append((0.90 + 0.10 * math.cos(a), 0.10 + 0.10 * math.sin(a)))
for i in range(1, 11):              # side, a little convex
    t = i / 10
    outline.append((0.998 - 0.16 * t + 0.03 * math.sin(math.pi * t), 0.117 + 0.60 * t))
for i in range(1, 15):              # a wide, soft shoulder
    a = math.radians(9 + 81 * i / 14)
    outline.append((0.436 + 0.406 * math.cos(a), 0.65 + 0.45 * math.sin(a)))
for i in range(1, 8):               # top, a shallow dimple
    t = i / 7
    outline.append((0.436 * (1 - t), 1.10 - 0.035 * t * t * (3 - 2 * t)))


def smooth(a, b, x):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def point(row, angle):
    row = min(len(outline) - 1, max(0, row))
    k = min(len(outline) - 2, int(row))
    f = row - k
    r = outline[k][0] * (1 - f) + outline[k + 1][0] * f
    y = outline[k][1] * (1 - f) + outline[k + 1][1] * f
    lobe = math.sqrt(math.cos(LOBES * angle / 2) ** 2 + 0.04)      # round outside, a crease between
    r *= 1 + 0.13 * smooth(0.25, 0.85, r) * (lobe - 0.72)
    return r * math.cos(angle), y, r * math.sin(angle)


def sub(a, b): return [p - q for p, q in zip(a, b)]
def dot(a, b): return sum(p * q for p, q in zip(a, b))
def cross(a, b): return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]
def unit(a):
    n = math.sqrt(dot(a, a))
    return [p / n for p in a]


verts, normals = [], []
for j in range(len(outline)):
    for i in range(AROUND):
        a = 2 * math.pi * i / AROUND
        verts.append(point(j, a))
        if j == len(outline) - 1:
            normals.append([0, 1, 0])
        else:
            normals.append(unit(cross(sub(point(j + 0.5, a), point(j - 0.5, a)), sub(point(j, a + 0.01), point(j, a - 0.01)))))

faces = []
for j in range(len(outline) - 1):
    for i in range(AROUND):
        a, b = j * AROUND + i, j * AROUND + (i + 1) % AROUND
        for f in ((a, a + AROUND, b), (b, a + AROUND, b + AROUND)):
            if len({tuple(round(x, 6) for x in verts[k]) for k in f}) < 3:
                continue                                            # at the pole
            mid = [sum(verts[k][c] for k in f) / 3 for c in range(3)]
            n = [sum(normals[k][c] for k in f) for c in range(3)]
            if dot(cross(sub(verts[f[1]], verts[f[0]]), sub(verts[f[2]], verts[f[0]])), n) < 0:
                f = (f[0], f[2], f[1])                              # counter-clockwise from outside
            to_eye = sub(EYE, mid)
            if dot(unit(n), unit(to_eye)) > -0.45:                  # room for leaning and twisting
                faces.append((dot(to_eye, to_eye), f))
faces.sort(key=lambda f: -f[0])

number, used, indices = {}, [], []
for _, f in faces:
    for k in f:
        if k not in number:
            number[k] = len(used)
            used.append(k)
        indices.append(number[k])

lines = [
    '/* SPDX-License-Identifier: MIT */',
    '/* Written by tools/gen_mesh.py; do not edit by hand. */',
    f'#define JELLY_VERTEX_COUNT {len(used)}',
    f'#define JELLY_TRIANGLE_COUNT {len(indices) // 3}',
    '/* The last four vertices are the corners of the viewport, for the ground. */',
    'static const JellyVertex jelly_vertices[JELLY_VERTEX_COUNT + 4] = {',
]
rows = []
for k in used:
    p = [round(c / SCALE * 32767) for c in verts[k]]
    n = [round(c * 127) for c in normals[k]]
    rows.append('{{%d,%d,%d,0},{%d,%d,%d,0}}' % (*p, *n))
for x, y in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
    rows.append('{{%d,%d,0,0},{0,0,0,0}}' % (x * 32767, y * 32767))
for i in range(0, len(rows), 4):
    lines.append('  ' + ', '.join(rows[i:i + 4]) + ',')
lines += ['};', 'static const unsigned short jelly_indices[JELLY_TRIANGLE_COUNT * 3] = {']
for i in range(0, len(indices), 24):
    lines.append('  ' + ','.join(map(str, indices[i:i + 24])) + ',')
lines += ['};', '']
(ROOT / 'host/mesh.h').write_text('\n'.join(lines), encoding='utf-8')
print(f'wrote host/mesh.h: {len(used)} vertices, {len(indices) // 3} triangles')
