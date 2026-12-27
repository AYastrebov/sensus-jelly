#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/ihu-tile-sim.py without the filling of pixels: every call of the program is made and checked, but the two draw calls paint nothing.

For the kit's checks of the host (logs, loop, trouble). They end after a fixed time, and a PC without a graphics card, such as GitHub's, needs
40 ms and more for a jelly: the program's timer then comes too rarely for what they wait for. The app's own tests do draw."""
import os
import sys
from pathlib import Path

os.environ['JELLY_NO_PIXELS'] = '1'
sim = str(Path(__file__).resolve().parents[1] / 'tools/ihu-tile-sim.py')
os.execv(sim, [sim, *sys.argv[1:]])
