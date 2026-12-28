"""Changes raylib 5.5 for the phone, in a copy of its source: python raylib.patch.py <original src> <copy>.
Each text has to be there exactly once, so another version of raylib stops the build instead of being changed wrongly."""
import os, shutil, sys

CHANGES = {
    'platforms/rcore_android.c': [
        ('EGL_CONTEXT_CLIENT_VERSION, 2,', 'EGL_CONTEXT_CLIENT_VERSION, 3,'),  # texture arrays and instancing need OpenGL ES 3
        # The country view is deep and edges should be smooth, but raylib would draw nothing on a phone that offers less.
        ('const EGLint framebufferAttribs[] =', 'EGLint framebufferAttribs[] ='),
        ('EGL_DEPTH_SIZE, 16,', 'EGL_DEPTH_SIZE, 24,'),
        ('''    eglChooseConfig(platform.device, framebufferAttribs, &platform.config, 1, &numConfigs);
''', '''    eglChooseConfig(platform.device, framebufferAttribs, &platform.config, 1, &numConfigs);
    for (int i = 1; (i < 4) && (numConfigs < 1); i++)
    {
        framebufferAttribs[9] = (i & 1)? 16 : 24;
        if (i > 1) framebufferAttribs[11] = framebufferAttribs[13] = 0;
        eglChooseConfig(platform.device, framebufferAttribs, &platform.config, 1, &numConfigs);
    }
    if (numConfigs < 1) return -1;
'''),
        # raylib stops inside PollInputEvents while the app is in the background. The game first gets one frame to save the battle.
        ('while ((pollResult = ALooper_pollOnce(platform.appEnabled? 0 : -1, NULL, &pollEvents, (void**)&platform.source)) > ALOOPER_POLL_TIMEOUT)',
         'static bool told = false;\n    while ((pollResult = ALooper_pollOnce((platform.appEnabled || !told)? 0 : -1, NULL, &pollEvents, (void**)&platform.source)) > ALOOPER_POLL_TIMEOUT)'),
        ('''            CORE.Window.shouldClose = true;
        }
    }
}''', '''            CORE.Window.shouldClose = true;
        }
    }
    told = !platform.appEnabled;
}'''),
        # Every finger event, also a tap that begins and ends between two frames (see client/Android.cpp).
        ('    // Register touch points count\n', '    extern void deviceTouch(const AInputEvent *event);\n    deviceTouch(event);\n\n    // Register touch points count\n'),
    ],
    'rlgl.h': [('glDrawBuffersEXT(count, buffers);', 'glDrawBuffers(count, buffers);')],  # part of ES 3 itself, so phones need not have the extension
    # Files are ordinary files in the game's own folder (see client/Android.cpp), and the fonts are the system's.
    'utils.c': [('''FILE *android_fopen(const char *fileName, const char *mode)
{''', '''#undef fopen
FILE *android_fopen(const char *fileName, const char *mode) { return fopen(fileName, mode); }
FILE *android_fopen_from_assets(const char *fileName, const char *mode)
{''')],
    # No sound, and no battery used for it, while the app is in the background.
    'raudio.c': [('''// Check if device has been initialized successfully
bool IsAudioDeviceReady(void)
{''', '''void deviceSound(bool on)
{
    if (!AUDIO.System.isReady) return;
    if (on) ma_device_start(&AUDIO.System.device);
    else ma_device_stop(&AUDIO.System.device);
}

// Check if device has been initialized successfully
bool IsAudioDeviceReady(void)
{''')],
}

source, target = sys.argv[1:3]
if not os.path.exists(target): shutil.copytree(source, target)
for name, changes in CHANGES.items():
    path = os.path.join(target, name)
    text = open(os.path.join(source, name), encoding='utf-8', newline='').read().replace('\r\n', '\n')
    for old, new in changes:
        if text.count(old) != 1:
            sys.exit(f'{name}: not the expected raylib 5.5 ({old.splitlines()[0]!r} found {text.count(old)} times)')
        text = text.replace(old, new)
    if open(path, encoding='utf-8', newline='').read() != text:  # what stays the same is not compiled again
        open(path, 'w', encoding='utf-8', newline='').write(text)
