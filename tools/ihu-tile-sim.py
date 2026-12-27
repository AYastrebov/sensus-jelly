#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.10"
# dependencies = ["unicorn>=2.1", "glfw>=2.7"]
# ///
# SPDX-License-Identifier: GPL-3.0-only
"""Jelly's tile simulator, with extra GL queries and VAO dispatch.

The shared sensus-kit simulator deliberately stops when a program asks for
`glGetVertexAttribPointerv`. This wrapper leaves that public simulator untouched:
it answers that ES 2 query through the PC driver, checks both attributes, the cull,
buffer and framebuffer state and the VAO binding, and dispatches the optional ES 3 calls. Its test-only
`--no-es3` option hides those optional exports to test the ES 2 fallback.
It is test infrastructure only and is not copied into the app package.

Derivative of sensus-kit/sim/ihu-tile-sim.py and ihu-sim.py, GPL-3.0-only (the text: kit/sim/ says where). The app itself is MIT.
"""
import importlib.util
import os
import sys
import time
from pathlib import Path

# Test-only switch for the fallback test. Remove it before the shared parser sees
# the command line; the guest still sees an ordinary simulator invocation.
NO_ES3 = '--no-es3' in sys.argv
if NO_ES3:
    sys.argv.remove('--no-es3')
# Test-only: --slow-gpu MS makes every body take that long, --slow-smooth MS only one
# that is drawn with several samples a pixel. For the test of the quality steps.
SLOW = {}
for option in ('--slow-gpu', '--slow-smooth'):
    if option in sys.argv:
        at = sys.argv.index(option)
        SLOW[option] = float(sys.argv[at + 1]) / 1000
        del sys.argv[at:at + 2]
# Test-only: --refuse-look N lets the body program of that look fail to link, as a driver might.
REFUSE = None
if '--refuse-look' in sys.argv:
    at = sys.argv.index('--refuse-look')
    REFUSE = b'#define LOOK %d\n' % int(sys.argv[at + 1])
    del sys.argv[at:at + 2]
NO_PIXELS = 'JELLY_NO_PIXELS' in os.environ           # tests/quick-sim.py
ES3_NAMES = frozenset(('glGenVertexArrays', 'glBindVertexArray', 'glDeleteVertexArrays', 'glIsVertexArray',
                       'glRenderbufferStorageMultisample', 'glBlitFramebuffer'))

HERE = Path(__file__).resolve().parent
KIT = Path(os.environ.get('KIT') or HERE.parent / 'kit').resolve()
SHARED = KIT / 'sim/ihu-tile-sim.py'
spec = importlib.util.spec_from_file_location('jelly_shared_tile_sim', SHARED)
shared = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shared)
S = shared.S


class JellyTileSim(shared.TileSim):
    """Add the query, ES 3 VAO dispatch, and state comparison this app needs."""

    def __init__(self, o):
        super().__init__(o)
        self._es3 = None
        self._refused = set()                 # shaders and programs of the look that --refuse-look names
        # The SDK spec is ES 2 only. These ES 3 calls are resolved by the
        # guest with GetProcAddressW after construction, so add their signatures
        # before the emulator starts and let the shared generic GL dispatcher
        # call the PC driver.
        self.glspec.update({
            'glGenVertexArrays': ('v', ['i', 'p']),
            'glBindVertexArray': ('v', ['i', 'i']),
            'glDeleteVertexArrays': ('v', ['i', 'p']),
            'glIsVertexArray': ('i', ['i']),
            'glRenderbufferStorageMultisample': ('v', ['i'] * 5),
            'glBlitFramebuffer': ('v', ['i'] * 10),
        })

    def GetProcAddressW(self, mod, name, *_):
        # Optional ES 3 exports may be hidden without turning the shared
        # simulator's "unknown export" diagnostic into a test failure.
        if NO_ES3 and getattr(self, 'mods', {}).get(mod) == 'libglesv2.dll' and self.wstr(name) in ES3_NAMES:
            return 0
        return super().GetProcAddressW(mod, name, *_)

    def glShaderSource(self, s, n, strs, lens):
        # the body's shaders alone have v_normal: the backdrop of the look still links
        if REFUSE and n == 2 and self.cstr(self.r32(strs)) == REFUSE and b'v_normal' in self.cstr(self.r32(strs + 4)):
            self._refused.add(('shader', s))
        return super().glShaderSource(s, n, strs, lens)

    def glAttachShader(self, program, shader):
        if ('shader', shader) in self._refused: self._refused.add(('program', program))
        return self.gl_call('glAttachShader', (program, shader))

    def glDeleteShader(self, shader):          # the driver gives the name out again
        self._refused.discard(('shader', shader))
        return self.gl_call('glDeleteShader', (shader,))

    def glDeleteProgram(self, program):
        self._refused.discard(('program', program))
        return self.gl_call('glDeleteProgram', (program,))

    def glGetProgramiv(self, program, pname, out):
        self.gl_call('glGetProgramiv', (program, pname, out))
        if pname == 0x8B82 and ('program', program) in self._refused: self.w32(out, 0)      # GL_LINK_STATUS

    def glUseProgram(self, program):
        if ('program', program) in self._refused: raise S.SimError(f'glUseProgram of the program {program}, which did not link')
        return self.gl_call('glUseProgram', (program,))

    def q_setProperty_QObject(self, o, name, v, *_):
        done = super().q_setProperty_QObject(o, name, v)
        if self.cstr(name) == b'look': print(f"sim: main.qml gets look {self.props['look']}", flush=True)
        return done

    def glDrawElements(self, *args):
        if NO_PIXELS: return None
        samples = S.C.c_int()
        self.gl.glGetIntegerv(0x80A9, S.C.byref(samples))          # GL_SAMPLES
        time.sleep(SLOW.get('--slow-gpu', 0) + (SLOW.get('--slow-smooth', 0) if samples.value else 0))
        return super().glDrawElements(*args)

    def glDrawArrays(self, *args):
        return None if NO_PIXELS else self.gl_call('glDrawArrays', args)

    def _has_es3(self):
        if self._es3 is None:
            self.gl.glGetString.restype = S.C.c_char_p
            self._es3 = (self.gl.glGetString(0x1F02) or b'').startswith(b'OpenGL ES 3')
        return self._es3

    def find(self, dll, name):
        if dll == 'libglesv2.dll' and name == 'glGetVertexAttribPointerv':
            return self.glGetVertexAttribPointerv
        return super().find(dll, name)

    def _attribute_pointer(self, index=0):
        """Return the PC driver's pointer/offset and its captured VBO binding."""
        value = S.C.c_void_p()
        fn = self.gl.glGetVertexAttribPointerv
        fn.restype = None
        fn.argtypes = [S.C.c_uint32, S.C.c_uint32, S.C.POINTER(S.C.c_void_p)]
        fn(index, 0x8645, S.C.byref(value))       # GL_VERTEX_ATTRIB_POINTER
        binding = S.C.c_int()
        self.gl.glGetVertexAttribiv(index, 0x889F, S.C.byref(binding))  # GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING
        return value.value or 0, binding.value

    def glGetVertexAttribPointerv(self, index, pname, out):
        if pname != 0x8645:
            raise S.SimError(f'glGetVertexAttribPointerv expects GL_VERTEX_ATTRIB_POINTER, not {pname:#x}')
        value, binding = self._attribute_pointer(index)
        if not binding and value:
            # Client pointers are host addresses in the simulator's guest mmap.
            # Convert them back so the guest can pass them to glVertexAttribPointer.
            if not self.host <= value < self.host + S.MEM:
                raise S.SimError(f'attribute pointer {value:#x} is outside the guest mmap')
            value -= self.host
        # With a VBO bound the value is an offset, not a host pointer: leave it raw.
        self.w32(out, value)

    def gl_state(self):
        out = super().gl_state()
        for index in (0, 1):
            for name, pname in (('enabled', 0x8622), ('size', 0x8623), ('stride', 0x8624), ('type', 0x8625),
                                ('normalized', 0x886A), ('buffer', 0x889F)):
                value = S.C.c_int()
                self.gl.glGetVertexAttribiv(index, pname, S.C.byref(value))
                out[f'attribute {index} {name}'] = value.value
            # Compare the driver's actual pointer as well as the scalar state.  The
            # guest-facing translation is exercised by glGetVertexAttribPointerv above.
            out[f'attribute {index} pointer'], _ = self._attribute_pointer(index)
        out['cull face'] = bool(self.gl.glIsEnabled(0x0B44))
        for name, pname in (('index buffer', 0x8895), ('cull mode', 0x0B45), ('front face', 0x0B46),
                            ('renderbuffer', 0x8CA7)):
            value = S.C.c_int()
            self.gl.glGetIntegerv(pname, S.C.byref(value))
            out[name] = value.value
        if self._has_es3():
            value = S.C.c_int()
            self.gl.glGetIntegerv(0x85B5, S.C.byref(value))  # GL_VERTEX_ARRAY_BINDING
            out['vertex array binding'] = value.value
            for name, pname in (('draw framebuffer', 0x8CA6), ('read framebuffer', 0x8CAA)):
                self.gl.glGetIntegerv(pname, S.C.byref(value))
                out[name] = value.value
        return out


# TileSim.main() looks up this global when it constructs the simulator.
shared.TileSim = JellyTileSim

if __name__ == '__main__':
    shared.main()
