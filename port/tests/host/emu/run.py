#!/usr/bin/env python3
"""Runs the original game in mupen64plus (core 2.5 or later, needs an X display) with the plugins rsp.c and input.c.

    run.py <rom> <directory of the built plugins> <game frames>

Settings are environment variables, see README.md. The emulator is the reference for compare.py."""
import ctypes as C, os, sys, tempfile, threading, time

LIB = os.environ.get('MUPEN_LIB', '/usr/lib/x86_64-linux-gnu')
LIMIT = float(os.environ.get('LIMIT', 1800))         # seconds
SHARE = os.environ.get('MUPEN_SHARE', '/usr/share/games/mupen64plus')

def main():
    rom, plugins, frames = sys.argv[1], os.path.abspath(sys.argv[2]), int(sys.argv[3])
    core = C.CDLL(LIB + '/libmupen64plus.so.2', mode=C.RTLD_GLOBAL)
    errors = []
    debug = C.CFUNCTYPE(None, C.c_void_p, C.c_int, C.c_char_p)(lambda c, level, m: errors.append(m.decode('latin1')) if level < 3 else None)
    state = C.CFUNCTYPE(None, C.c_void_p, C.c_int, C.c_int)(lambda c, p, v: None)
    def ok(result, what):
        if result: sys.exit(f'{what}: error {result} {errors[-3:]}')
    with tempfile.TemporaryDirectory() as work:
        ok(core.CoreStartup(0x20001, work.encode(), SHARE.encode(), None, debug, None, state), 'start')
        def setting(section, name, value):
            h = C.c_void_p(); core.ConfigOpenSection(section.encode(), C.byref(h))
            t = {str: 4, bool: 3, int: 1}[type(value)]
            ok(core.ConfigSetParameter(h, name.encode(), t, C.c_char_p(value.encode()) if t == 4 else C.byref(C.c_int(value))), name)
        setting('Core', 'R4300Emulator', int(os.environ.get('CPU', 2))); setting('Core', 'OnScreenDisplay', False); setting('Core', 'DisableExtraMem', True)
        for name in ('SaveSRAMPath', 'SaveStatePath', 'ScreenshotPath'): setting('Core', name, work + '/')
        setting('Video-General', 'ScreenWidth', 320); setting('Video-General', 'ScreenHeight', 240); setting('Video-General', 'Fullscreen', False)
        data = open(rom, 'rb').read()
        ok(core.CoreDoCommand(1, len(data), C.c_char_p(data)), 'open ROM')
        handle, loaded = C.c_void_p(core._handle), {}
        for kind, path in ((2, LIB + '/mupen64plus/mupen64plus-video-rice.so'), (4, plugins + '/input.so'), (1, plugins + '/rsp.so')):
            loaded[kind] = C.CDLL(path)
            ok(loaded[kind].PluginStartup(handle, None, debug), path)
        for kind in (2, 3, 4, 1):
            r = core.CoreAttachPlugin(kind, C.c_void_p(loaded[kind]._handle) if kind in loaded else None)
            if kind != 3: ok(r, f'attach {kind}')
        count = C.c_int.in_dll(loaded[1], 'frames')
        C.c_void_p.in_dll(loaded[4], 'frame_counter').value = C.addressof(count)
        started, first = time.time(), [True]
        def vertical_blank(_):
            if first[0]: core.CoreDoCommand(17, 5, C.byref(C.c_int(0))); first[0] = False      # no speed limit
            if count.value >= frames: core.CoreDoCommand(6, 0, None)
        callback = C.CFUNCTYPE(None, C.c_uint)(vertical_blank)
        core.CoreDoCommand(15, 0, callback)
        def stuck():
            print(f'emulator: no end after {LIMIT:.0f} s, {count.value} frames', flush=True)
            os._exit(1)
        timer = threading.Timer(LIMIT, stuck); timer.daemon = True; timer.start()
        ok(core.CoreDoCommand(5, 0, None), 'run')
        print(f'emulator: {count.value} frames in {time.time() - started:.0f} s', flush=True)
        if count.value < frames: print(f'stopped early {errors[-3:]}', flush=True)
    os._exit(count.value < frames)          # the plugins do not close cleanly

main()
