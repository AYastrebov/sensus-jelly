# Jelly

A wobbling jelly to drag and poke, for Volvo Sensus head units (IHU, Windows Embedded Compact 7 with Qt 5.1). **No car has run it yet:** it was tried on a PC only, in a simulator and in an emulation of the head unit.

**[A short tour is on its page](https://ayastrebov.github.io/sensus-jelly/).**

> [!CAUTION]
> Unofficial software can permanently damage a head unit. You use this at your own risk, and only while parked.

| At rest | Dragged | Soap bubble | Liquid metal | Stress map |
|---|---|---|---|---|
| ![Jelly](images/jelly-full.png) | ![Dragged to the side](images/jelly-lean.png) | ![Soap bubble](images/jelly-soap.png) | ![Liquid metal](images/jelly-metal.png) | ![Stress map](images/jelly-stress.png) |

The pictures are from the unit's own system in an emulator on a PC, and so is the speed in them.

- Drag it sideways to bend it, up or down to stretch or press it. Poke it for a dent. Let go, and it swings until it rests. One finger.
- **Next look** goes through jelly, soap bubble, liquid metal and a stress map, which shows where the skin is pulled and pressed.
- If the unit is too slow, it leaves out smooth edges, then some bubbles, then resolution. The line at the bottom says how fast it is and what is left out.
- It makes no sound, does not go online, and asks the car nothing. It cannot tell whether the car drives: **do not use it while driving.**

**[How it is made](docs/how-it-works.md)**: the shape, the springs, the shaders, what made it look good, and what to change for another flavour.

## Install

With [Homebrew](https://github.com/aaayd/SPAppstore) on the unit: **Repositories**, **Add repository**, type `AYastrebov/sensus-apps`, **Add**, then the **Branch** button under it and `beta`. Then **Apps**, **Jelly**, **Install**, while parked. It is listed for the IHU 3.2.
The package of each version is also on the [releases](../../releases) page, as the zip that Homebrew takes. [What changed in each version](CHANGELOG.md).
Read [what to know first](https://github.com/AYastrebov/sensus-apps#readme), above all with an IHU 3.0 or 3.1.

## If you try it in a car

Please [say how it went](../../issues), with your IHU version. While parked: leave the tile open for 15 seconds, then the full screen, then each look for 5 seconds, and drag it a little.
The log is in `\HDD3\homebrew\logs\Jelly`, and with a USB stick plugged in while the app is open also on the stick, as `Jelly.log`. It has the name of the graphics chip, the frames per second, and in the lines with `timed:` how long one frame takes to draw.

## Building

On Linux, with clang, lld, llvm, make, Python 3 and uv; ImageMagick for the icons. The view program, the build and the simulator are [sensus-kit](https://github.com/AYastrebov/sensus-kit), pinned in `kit/`:

```sh
git clone --recursive https://github.com/AYastrebov/sensus-jelly
make            # build/pkg, the package
make test       # the program in the simulator, the page in the PC's Qt: every line must say PASS
make run-local  # by hand in the simulator: F full screen, T tile, H hide
make shots      # the pictures above, in build/shots
make dist       # the package as a zip
```

## Licences

This app: MIT, `LICENSE`. The springs and the finishes owe much to [Booboink](https://github.com/SlimeCodex/Booboink) by SlimeCodex (MIT): `THIRD-PARTY.md`, which also has the other people's parts. `tools/ihu-tile-sim.py`, for the tests only, is GPL 3.0. Not affiliated with Volvo.
