# Jelly

A tile app for Volvo Sensus head units (IHU): Windows CE 7 on ARM, Qt 5.1.0, 768x1024 portrait. PackageID `0x000000BC`: never change it.
**Read `kit/AGENTS.md` first**: the kit (`kit/`, a pinned submodule of sensus-kit) has the view program, the build, the simulator, and the rules that keep a unit working. They hold here.

## Layout

- `qml/main.qml`: the page. `import QtQuick 2.0` and ES5 only. `Button.qml` comes from `kit/qml`; a file of the same name here would replace it.
- `host/jelly.c`: the springs, the touch, the quality steps, and the drawing in Qt's OpenGL context. It puts back every setting it changes; a new one must be saved, restored, and compared in `gl_state()` of `tools/ihu-tile-sim.py`.
- `host/shaders.h`: the bending, the backdrop and the four looks. A look whose shaders a driver refuses is left out (`refused` in `jelly.c`). `host/mesh.h` is written by `tools/gen_mesh.py`: change that.
- `host/page.def`: the page's signals and the function for each.
- **`docs/how-it-works.md` says why each number is what it is.** Read it before you change the look, and keep it true.
- `app.conf`: name, ID and version, for the manifest and the program. `LOG_NAME` in the `Makefile` is the folder of the logs on a unit: never change it.
- `tests/run.py`: the program in the simulator and the page in the PC's Qt, with `kit/sim/ihu_app.py`. `tests/shots.py` (`make shots`): the pictures for `images/`.
- `tools/ihu-tile-sim.py`: the kit's simulator with the OpenGL calls it lacks, a check of all settings after each frame, and `--slow-gpu MS`, `--slow-smooth MS`, `--no-es3`, `--refuse-look N` for the tests. `tests/quick-sim.py` is the same without painting, for the kit's host checks.
- `site/page.json`: the texts and pictures of the landing page, which `kit/tools/ihu-site.py` makes with `app.conf` and GitHub serves on each push to `main` (`.github/workflows/pages.yml`). `make site` makes it in `build/site`. Keep it true to the README: what it does, and what has run in a car.
- `kit/`: never edit it here. Change the kit in its own repository, then move the pin: `git -C kit fetch && git -C kit checkout <commit> && git add kit`.

## Build and test

```sh
git submodule update --init      # once per clone
make test                        # 14 PASS lines; ONLY="looks page" for some; pictures in build/test
make test KIT=../sensus-kit      # against a kit that is being changed
make run-local                   # by hand in the simulator; the kit's `make run` stops at a call it does not know
LIBGL_ALWAYS_SOFTWARE=1 taskset -c 0-3 make test     # as GitHub runs it, without a graphics card
```

A pass says nothing about a car: say "simulator only" of a version until somebody reports a run in a car, with the IHU version.

## Release

`kit/skills/sensus-kit/scripts/release.py` has the steps and checks them: version in `app.conf`, `CHANGELOG.md`, tests, a tag `v<VersionName>`, the package. Ask the maintainer before a tag is pushed or a package goes to the store.
