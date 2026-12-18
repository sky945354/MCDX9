# MC DX9 Renderer

An experimental Fabric mod for Minecraft 1.20.1 that adds a native Direct3D 9 render backend to
Blaze3D, so machines that cannot provide the OpenGL 3.2 core context Minecraft asks for have a
path back into the game.

This project is written with AI assistance and reviewed, compiled and tested by its author.

## Status

| Version | State |
| --- | --- |
| 0.2.0 | Released. Backend selector, restart notice, platform gate, software-render detection, renderer mod scan. **No Direct3D 9 rendering code at all.** |
| 0.3.0 | In development, no jar published yet. Adds the first real Direct3D 9 code: a device created on the game window, a clear, a present, and the JNI layer that drives it. |

## What the mod does today

* Adds a **Render backend** selector to Video Settings, cycling through `Automatic`, `OpenGL` and
  `Direct3D 9`.
* Writes the choice to `config/mcdx9.properties` immediately, but only reads it at the next launch.
  The game is never restarted for you.
* Draws a red line under the button: *Restart the game for this to take effect*.
* Detects software rasterizers — `llvmpipe`, `softpipe`, `swrast`, `Microsoft Basic Render` — and
  names the renderer in the warning. A software context can report OpenGL 4.5 and still be running
  entirely on the CPU, so the version string alone proves nothing.
* Scans for renderer mods that would fight the backend and warns when it finds one.
* Tested on Minecraft 1.20.1, Fabric Loader 0.20.1, Fabric API 0.92.13, Java 17.

## Direct3D 9 in 0.3.0

### A half-render backend, not a replacement

Direct3D 9 does not take over Blaze3D here. It draws a subset of the frame; OpenGL keeps the rest
and does the final composite. The goal is to take work off the CPU rasterizer, not to reimplement
the renderer.

This is a deliberate scope decision. A full replacement needs a GL-to-D3D9 translation layer on
the scale of Gallium Nine, and on the hardware this mod targets that layer would cost more than it
saves.

### Phase A — proving the chain

The first milestone is small and has to succeed before any terrain code is written:

1. A Mixin intercepts `Window#swapBuffers`, which is the only place OpenGL hands a finished frame to
   the screen.
2. The window handle comes from `GLFWNativeWin32.glfwGetWin32Window`.
3. `Direct3DCreate9` and `CreateDevice(D3DDEVTYPE_HAL)` create a device on that handle.
4. Each frame clears to magenta and presents.

Magenta is used on purpose: it cannot occur naturally in Minecraft, so if the screen turns magenta
the device is genuinely drawing, and the result is not confused with a frozen game.

The first three frames still let OpenGL swap normally so the device can settle; after that, GL's
swap is cancelled only when the present call returned success. Any failure returns immediately
without cancelling, so the game falls back to OpenGL on that frame instead of going black.

### Why both APIs never present

Direct3D 9 and OpenGL presenting to the same window fight over the front buffer: one overwrites the
other, frames alternate, and the result tears or flickers. There is no supported way to interleave
them on the same handle.

So this mod does not try. Once the Direct3D 9 path is active it owns the window and OpenGL's swap
is cancelled. The two never run at the same time.

### Phase B — getting pixels back into OpenGL

To have Direct3D 9 and OpenGL content in the same frame, Direct3D 9 has to stop touching the window
entirely and render offscreen:

```
Direct3D 9 renders into an offscreen render target (A8R8G8B8)
  -> GetRenderTargetData copies it into a system memory surface
  -> LockRect returns pBits and a pitch
  -> rows are copied one by one into a direct ByteBuffer (pitch is not width * 4)
  -> glTexSubImage2D uploads it as a BGRA texture
  -> OpenGL draws a fullscreen quad and presents
```

OpenGL always presents; Direct3D 9 never does.

There is no zero-copy path here. `WGL_NV_DX_interop` lets OpenGL textures and Direct3D 9 surfaces
share memory, but it is an NVIDIA extension and the Intel driver does not expose it, so the pixels
have to pass through system memory.

That readback is not free: a full 854×480 frame costs several milliseconds per copy, which is too
much to do every frame. The transition plan is to lower the offscreen resolution, update only the
region that changed, and update every other frame where the content allows it.

### What Direct3D 9 covers, and what it does not

| Content | Rendered by |
| --- | --- |
| Sky and background clear | Direct3D 9 |
| Simple static block layers (through the offscreen readback) | Direct3D 9 |
| Final composite and present | OpenGL |
| GUI and font | OpenGL |
| Entities and particles | OpenGL |
| Water, translucent and complex blocks | OpenGL |
| Fog | OpenGL |
| Chunk pipeline owned by Sodium or Iris | neither |

If a chunk renderer such as Sodium or Iris is installed, this mod stays out of the way entirely.

## It does not fully replace OpenGL

Minecraft 1.20.1 needs an OpenGL 3.2 core context before it shows a window. If the GPU in your
machine cannot provide that context, the only way to start the game today is software rendering —
Mesa llvmpipe, or the software renderer some launchers ship.

Software rendering does work, and it is CPU-bound: expect the view distance forced down to a couple
of chunks, world generation taking a long time, and frame rates in the low single digits. That gap
is exactly what this mod exists to fill.

The 0.3.0 target is a view distance of 4 to 6 chunks at around 30 frames per second. That is well
below what a discrete GPU does, and it is the point: beating the software rasterizer is the win
condition, and chasing 60+ is not.

Until the Direct3D 9 path actually draws frames, treat this as a development preview.

## Compatibility

A replacement render backend occupies the same layer that Sodium, Iris, Embeddium, Rubidium,
Magnesium, OptiFine, OptiFabric, Canvas, Nvidium and VulkanMod rewrite or hook into. Running them
together with a Direct3D 9 backend is a crash or a black screen, not a slow game.

These mods are built on OpenGL semantics — vertex array objects, GLSL, buffer objects — that
Direct3D 9 does not provide. Making them run on this backend needs a full translation layer, which
is a separate project. Compatibility here is not a configuration issue that can be switched on.

So from 0.3.0 the mod does not merely warn: when one of them is detected, the Direct3D 9 backend
is **not initialised at all**, and the game keeps rendering through OpenGL. The red line under the
selector names the mod that was found.

A config key `forceD3D9WithConflicts=true` overrides this, for people who know what they are doing.
It is deliberately not exposed in the interface.

No hard `breaks` entry is declared in `fabric.mod.json`, so installing this mod cannot stop a mod
pack from starting.

## Roadmap

* **Hardware acceleration gate.** A Direct3D 9 device is accepted only when it is a HAL device
  (`D3DDEVTYPE_HAL`) that reports vertex and pixel shader 3.0 or newer and at least 4096×4096
  textures. A REF or software Direct3D 9 device is slower than the llvmpipe path it would replace,
  so anything below that line falls back to `Automatic` with a red notice instead of shipping a
  worse experience.
* **Chunk terrain.** Terrain is uploaded per 16×16×16 section into vertex and index buffers,
  sampled from the texture atlas at half-texel offsets to kill seams, culled per section, and
  throttled per frame. Drawing the world as one giant batch, or rebuilding a buffer in the middle
  of a frame, is what makes terrain look like floating blocks when you move fast.
* **Renderer mods.** As described above: step aside rather than half-support them.

## Requirements

* Minecraft 1.20.1
* Fabric Loader 0.15 or newer
* Fabric API
* Java 17
* Windows — Direct3D 9 is a Windows API

Fabric Loader 0.15 and newer already bundles MixinExtras, so nothing extra has to be installed for
it.

## On other platforms

The selector stays visible on Android, iOS, macOS and Linux, but it is disabled and reads
*DX renderer not supported*, with a red note that Linux / macOS support may come later. The stored
backend is forced back to `Automatic`, so a config folder copied from a Windows machine cannot push
a dead setting onto a platform where it can never work.

Platform detection matches `os.name` with `startsWith("windows")`. macOS reports `Darwin`, which
contains the substring `win` and would be misclassified by a `contains` check.

## Languages

The interface ships with translation files for all 144 language codes bundled with Minecraft 1.20.1,
plus `en_us`, which serves as the fallback. Major languages are translated by hand; the rest fall
back to English until a translation is contributed. `Direct3D 9` and `OpenGL` are product names and
are never translated.

Language files live in `src/main/resources/assets/mcdx9/lang/`. When a new string is added, every
file gets the key appended; existing translations are never regenerated.

## Building from source

```
# JDK 17 required
set GRADLE_USER_HOME=<your gradle home>
gradle build
```

The jar lands in `build/libs/`.

0.3.0 adds a native layer. Build it before packaging, or the Direct3D 9 backend will fail to load:

```
# Point at a JDK 17 and a MinGW-w64 toolchain
set MCDX9_JDK=<your jdk 17>
set MINGW=<your mingw64 bin>

native\build-native.bat
```

The DLL is written to `src/main/resources/natives/` and packed into the jar automatically. The Java
side loads it from there at runtime and extracts it to a temporary directory, so players never copy
a DLL by hand.

## License

MIT.
