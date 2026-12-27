#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Checks of Jelly. These are PC checks, not evidence of speed or installability on an IHU."""
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

KIT = Path(os.environ.get('KIT') or Path(__file__).resolve().parents[1] / 'kit')
sys.path.insert(0, str(KIT / 'sim'))
from ihu_app import App  # noqa: E402
import ihu_app  # noqa: E402
import ihu_logs  # noqa: E402
import ihu_loop  # noqa: E402
import ihu_trouble  # noqa: E402

# The shared simulator intentionally lacks glGetVertexAttribPointerv. Use the
# adapter in tools/ for every shared check.
LOCAL_SIM = Path(__file__).resolve().parents[1] / 'tools/ihu-tile-sim.py'
ihu_app.SIM = LOCAL_SIM
for module in (ihu_logs, ihu_loop, ihu_trouble):
    module.SIM = LOCAL_SIM.parents[1] / 'tests/quick-sim.py'

MESH = (Path(__file__).resolve().parents[1] / 'host/mesh.h').read_text()
TRIANGLES = int(re.search(r'JELLY_TRIANGLE_COUNT (\d+)', MESH)[1])

app = App(sys.argv[1], sys.argv[2], sys.argv[3:])


def native():
    shot = app.out / 'native.png'
    log, bad, _ = app.unit(
        'native',
        f'--unit 3.0 --cpu a9 --state 0.3,3 --state 1.2,4 --shot 2.2,{shot} --exit-after 3.2')
    for text in ('[unit] IHU 3.0', f'[jelly] start: {TRIANGLES} triangles', f'[jelly] first draw: {TRIANGLES} triangles',
                 '[jelly] GL vendor:', '[jelly] GL renderer:', '[jelly] GL version:',
                 '[jelly] GL extensions', '[jelly] GL samples ', '[jelly] ES 3 vertex-array',
                 '[jelly] viewport 8,575 748 x 233', '[jelly] viewport 10,148 748 x 660',
                 'OpenGL error 0', '[jelly] fps '):
        if text not in log:
            bad.append(f'no {text!r} in the native log')
    if '[jelly] ES 3 vertex-array path ready' in log and '[jelly] ES 3 vertex-array draw and restore, OpenGL error 0' not in log:
        bad.append('the validated ES 3 vertex array did not draw and restore successfully')
    if '[jelly] ES 3 vertex-array path ready' in log:
        for size in ('748 x 233', '748 x 660'):
            if f'[jelly] framebuffer with 4 samples, {size}: status 8cd5' not in log:
                bad.append(f'no complete multisampled framebuffer of {size}')
        if '[jelly] smooth edges copied to the window, OpenGL error 0' not in log:
            bad.append('the smooth edges did not reach the window')
    if not shot.is_file() or shot.stat().st_size < 1000:
        bad.append('the native simulator did not write a picture')
    return bad


def touch():
    log, bad, _ = app.unit(
        'touch', '--state 0.3,3 --drag 1,384,650,500,700 --exit-after 3')
    for text in ('[jelly] press 384,650', '[jelly] release deformation'):
        if text not in log:
            bad.append(f'no {text!r} in the touch log')
    return bad


def looks():
    """Every finish compiles and draws, and after the last comes the first."""
    names = ('jelly', 'soap', 'metal', 'stress')
    shots = [app.out / f'look-{n}.png' for n in names]
    log, bad, _ = app.unit(
        'looks', '--state 0.3,4 ' + ' '.join(f'--shot {1.2 + i},{s} --signal {1.5 + i},nextLook' for i, s in enumerate(shots)) + ' --exit-after 5')
    for i in (1, 2, 3, 0):
        if f'[jelly] look {i}\n' not in log:
            bad.append(f'look {i} was not reached')
    if 'does not compile' in log or 'does not link' in log or 'does not work here' in log:
        bad.append('a look has no program')
    pictures = [s.read_bytes() if s.is_file() else b'' for s in shots]
    if not all(pictures) or len(set(pictures)) != len(names):
        bad.append('the looks do not give four different pictures')
    return bad


def refused():
    """A look whose program does not link is left out, for good, and the ones after it are still reached."""
    log, bad, _ = app.unit(
        'refused', '--refuse-look 1 --state 0.3,4 ' + ' '.join(f'--signal {1.5 + i},nextLook' for i in range(4)) + ' --exit-after 8')
    want = ['[jelly] look 1\n', '[jelly] the program does not link', '[jelly] look 1 does not work here', '[jelly] look 3\n', '[jelly] look 0\n', '[jelly] look 2\n']
    at = -1
    for text in want:                          # 1 is refused and 2 comes instead; then 3, 0, and 2 again without a try of 1
        at = log.find(text, at + 1)
        if at < 0: bad.append(f'no {text.strip()!r} in the log, in this order: {[w.strip() for w in want]}'); break
    if log.count('[jelly] look 1\n') != 1 or log.count('does not link') != 1: bad.append('the refused look was tried again')
    if 'main.qml gets look 2' not in log: bad.append('the page does not hear which look came instead')
    return bad


def steps():
    """A slow graphics chip: only as much is left out as helps, and nothing if nothing helps."""
    runs = {
        'smooth': ('--slow-smooth 60 --exit-after 8',
                   ['quality 0, look 0, 748 x 660: one frame takes', 'full screen goes from quality 0 to 1',
                    'quality 1, look 0, 748 x 660: one frame takes'], ['to 2', 'to 3']),
        'all': ('--slow-gpu 250 --exit-after 18',
                ['from quality 0 to 1', 'from quality 1 to 2', 'from quality 2 to 3',
                 'framebuffer with 1 samples, 498 x 440: status 8cd5', 'back to full quality',
                 'framebuffer with 4 samples, 748 x 660: status 8cd5'], []),
        'es2': ('--no-es3 --slow-gpu 250 --exit-after 11', ['from quality 0 to 2', 'back to full quality'], ['to 1', 'to 3']),
    }
    with ThreadPoolExecutor(3) as pool:
        waiting = [pool.submit(app.scene, f'steps-{n}', '--state 0.3,4 ' + args, want, never) for n, (args, want, never) in runs.items()]
        # with the PC's software renderer even fewer things to draw are too many
        soft = lambda n: 'llvmpipe' in (app.out / f'steps-{n}/log.txt').read_text()
        return [f'{n}: {b}' for n, w in zip(runs, waiting) for b in w.result()
                if not (n == 'smooth' and 'is in the log' in b and soft(n))]


def fallback():
    log, bad, _ = app.unit(
        'fallback', '--without libglesv2.dll --state 0.3,3 --exit-after 2')
    for text in ('[jelly] libGLESv2.dll: error', 'GLES 2 unavailable; static fallback'):
        if text not in log:
            bad.append(f'no {text!r} in the no-GLES log')
    if '[jelly] fps ' in log:
        bad.append('fps is reported although no native renderer drew')
    return bad


def es2_fallback():
    log, bad, _ = app.unit(
        'es2-fallback', '--no-es3 --state 0.3,3 --exit-after 2')
    for text in (f'[jelly] first draw: {TRIANGLES} triangles',
                 '[jelly] ES 3 vertex-array path unavailable; using ES 2 restore'):
        if text not in log:
            bad.append(f'no {text!r} in the ES 2 fallback log')
    if '[jelly] framebuffer with 4 samples' in log:
        bad.append('the ES 2 fallback used the hidden multisampled framebuffer')
    if '[jelly] ES 3 vertex-array draw and restore' in log:
        bad.append('the ES 2 fallback used the hidden ES 3 vertex array')
    return bad


def page():
    p = app.page()
    if p.bad:
        return p.result()
    p.hear('touched')
    p.expect('the trial mesh is described by the host property', p.get('triangles'), 0)
    p.expect('the PC page starts with the fallback', p.find('fallback').property('visible'), True)
    p.expect('tile jelly geometry', (p.get('jellyX'), p.get('jellyY'), p.get('jellyWidth'), p.get('jellyHeight')),
             (8, 575, 748, 233))
    im = p.shot('tile')
    p.outside(im, (4, 600), (300, 315), (300, 900))
    p.expect('inside the tile', im.pixelColor(12, 890).name(), '#101820')

    p.tap('fullScreen')
    p.expect('full screen is asked for', [x for x in p.told if x[0] == 'wantsFullScreen'], [('wantsFullScreen',)])

    # A real drag through the QML MouseArea, in absolute screen coordinates.
    from PySide6.QtCore import QPoint, Qt
    from PySide6.QtTest import QTest
    area = p.find('jellyTouch')
    if not area:
        p.bad.append('nothing is named jellyTouch')
    else:
        centre = area.mapToScene(area.boundingRect().center())
        start = QPoint(int(centre.x()), int(centre.y()))
        end = QPoint(start.x() + 45, start.y() + 25)
        QTest.mousePress(p.view, Qt.LeftButton, Qt.NoModifier, start)
        QTest.mouseMove(p.view, end)
        QTest.mouseRelease(p.view, Qt.LeftButton, Qt.NoModifier, end)
        p.app.processEvents()
    touches = [x for x in p.told if x[0] == 'touched']
    if not touches or touches[0][1] != 1 or touches[-1][1] != 0 or not any(x[1] == 2 for x in touches):
        p.bad.append(f'the drag did not produce press, move and release: {touches}')
    for item in touches:
        if len(item) != 4 or not (8 <= item[2] <= 756 and 575 <= item[3] <= 808):
            p.bad.append(f'touch coordinates are not absolute tile coordinates: {item}')

    if area:                                   # the unit takes the finger away: the page lets go
        before = len(touches)
        QTest.mousePress(p.view, Qt.LeftButton, Qt.NoModifier, start)
        area.canceled.emit()
        p.app.processEvents()
        after = [x for x in p.told if x[0] == 'touched'][before:]
        if not after or after[-1][1] != 0: p.bad.append(f'a cancelled touch does not let go: {after}')
        QTest.mouseRelease(p.view, Qt.LeftButton, Qt.NoModifier, start)

    p.hear('nextLook')
    p.set('nativeReady', 1)
    p.tap('nextLook')
    p.expect('the next look is asked for', [x for x in p.told if x[0] == 'nextLook'], [('nextLook',)])
    p.expect('native readiness hides the fallback', p.find('fallback').property('visible'), False)
    p.set('nativeReady', 0)
    p.set('triangles', 256)
    p.set('fps', 42)
    p.expect('host properties reach the page', (p.get('triangles'), p.get('fps')), (256, 42))
    p.place(10, 56, 748, 856, 1)
    p.expect('full-screen jelly geometry', (p.get('jellyX'), p.get('jellyY'), p.get('jellyWidth'), p.get('jellyHeight')),
             (10, 148, 748, 660))
    im = p.shot('full')
    p.outside(im, (4, 600), (300, 20), (300, 950))
    return p.result()


results = app.together({'native': native, 'touch': touch, 'looks': looks, 'refused': refused, 'steps': steps, 'fallback': fallback, 'es2-fallback': es2_fallback})
results.update(app.usual())
if not app.only or 'page' in app.only:
    results['page'] = page()       # last: Qt wants the first thread
app.report(results)
