#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The pictures of README.md and the landing page: `make shots`, then copy build/shots/*.png to images/.

The page is drawn by the PC's Qt and the jelly by the real program in the simulator, so the two are put together here."""
import os
import re
import sys
from pathlib import Path

KIT = Path(os.environ.get('KIT') or Path(__file__).resolve().parents[1] / 'kit')
sys.path.insert(0, str(KIT / 'sim'))
import ihu_app  # noqa: E402

ihu_app.SIM = Path(__file__).resolve().parents[1] / 'tools/ihu-tile-sim.py'
app = ihu_app.App(sys.argv[1], sys.argv[2])
gl = {n: app.out / f'gl-{n}.png' for n in ('tile', 'jelly', 'lean', 'soap', 'metal', 'stress')}
runs = app.together({
    'tile': lambda: app.unit('tile', f'--state 0.3,3 --shot 4,{gl["tile"]} --exit-after 4.4')[1],
    'full': lambda: app.unit('full', f'--state 0.3,4 --shot 4,{gl["jelly"]} --drag 5,384,420,640,440 --shot 5.3,{gl["lean"]} --signal 6,nextLook '
                             f'--shot 8,{gl["soap"]} --signal 8.2,nextLook --shot 9,{gl["metal"]} --signal 9.2,nextLook '
                             f'--hold 9.4,300,480,150,440,0.6 --shot 10,{gl["stress"]} --exit-after 10.4')[1]})
bad = [b for r in runs.values() for b in r]

from PySide6.QtCore import QPoint, QRect  # noqa: E402
from PySide6.QtGui import QImage, QPainter  # noqa: E402

# what the simulator really had on this PC
speed = int(re.findall(r'\[jelly\] fps (\d+)', (app.out / 'full/log.txt').read_text())[2])
p = app.page()
bad += p.bad
for k, v in {'nativeReady': 1, 'fps': speed, 'status': 'Drag it, poke it, let go'}.items(): p.set(k, v)
for name, shot in gl.items():
    if name == 'jelly': p.place(10, 56, 748, 856, 1)
    p.set('look', {'soap': 1, 'metal': 2, 'stress': 3}.get(name, 0))
    page = p.shot('page').convertToFormat(QImage.Format.Format_RGB32)
    where = QRect(*(p.get(k) for k in ('jellyX', 'jellyY', 'jellyWidth', 'jellyHeight')))
    with QPainter(page) as put: put.drawImage(QPoint(where.x(), where.y()), QImage(str(shot)), where)
    cut = QRect(8, 320, 748, 576) if name == 'tile' else QRect(10, 56, 748, 856)
    page.copy(cut).save(str(app.out / f'jelly-{name}.png'))
print('\n'.join(bad) or 'pictures: ' + str(app.out))
sys.stdout.flush()
os._exit(bool(bad))
