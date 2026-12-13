# MC DX9 Renderer

An experimental Fabric mod for Minecraft 1.20.1 that aims to replace the Blaze3D OpenGL

backend with a native Direct3D 9 backend, so machines that cannot provide the OpenGL 3.2

core context Minecraft asks for can still launch and draw the game.

This project is written with AI assistance and reviewed, compiled and tested by its

author.

## Status

0.1.0 is a foundation release, not a working renderer yet.



* A render backend selector is added to **Video Settings**, cycling through

  `Automatic`, `OpenGL` and `Direct3D 9`.

* The choice is written to `config/mcdx9.properties` immediately, but it is only read at

  the next launch. The game is never restarted for you.

* After a switch a red line appears under the button: *Restart the game for this to take*

  *effect*.

* The Direct3D 9 backend is not wired into Blaze3D yet. Selecting it logs a warning and

  the game keeps rendering through OpenGL.

## It does not fully replace OpenGL yet

Minecraft 1.20.1 needs an OpenGL 3.2 core context before it shows a window. If the GPU in

your machine cannot provide that context, the only way to start the game today is software

rendering — Mesa llvmpipe, or the software renderer some launchers ship.

Software rendering does work, and it is CPU-bound: expect the view distance to be forced

down to a couple of chunks and frame rates in the low single digits. That gap is exactly

what this mod exists to fill. Until the Direct3D 9 path actually draws frames, treat this

as a development preview.

## Compatibility

A replacement render backend occupies the same layer that Sodium, Iris, Embeddium,

Rubidium, Magnesium, OptiFine, OptiFabric, Canvas and Nvidium rewrite or hook into.

Running them together is a crash or a black screen, not a slow game.

The mod scans for those mods at startup and prints a red warning under the backend

selector when it finds one. Nothing is blocked yet, because the Direct3D 9 backend does

not render anything at this stage. The list will be promoted to a hard incompatibility

once the backend really takes over the pipeline.

## Roadmap



* **Hardware acceleration gate.** A Direct3D 9 device is accepted only when it is a HAL

  device (`D3DDEVTYPE_HAL`) that reports vertex and pixel shader 2.0 or newer and at least

  2048×2048 textures. A REF or software D3D9 device is slower than the llvmpipe path it

  would replace, so anything below that line falls back to `Automatic` with a red notice

  instead of shipping a worse experience.

* **Chunk terrain.** Terrain is uploaded per 16×16×16 section into vertex and index

  buffers, sampled from the texture atlas at half-texel offsets to kill seams, culled per

  section, and throttled per frame. Drawing the world as one giant batch, or rebuilding a

  buffer in the middle of a frame, is what makes terrain look like floating blocks when you

  move fast.

* **Renderer mods.** Sodium, Iris, Embeddium and friends are built on OpenGL semantics —

  VAO, GLSL, buffer objects — that Direct3D 9 does not provide. Making them run on this

  backend needs a full GL-to-D3D9 translation layer, which is a separate project on the

  scale of Gallium Nine, and its overhead would eat most of what Sodium saves. Until then

  this mod steps aside instead of half-supporting them.

## Requirements



* Minecraft 1.20.1

* Fabric Loader 0.15 or newer

* Fabric API

* Java 17

* Windows — Direct3D 9 is a Windows API

## On other platforms

The selector stays visible on Android, iOS, macOS and Linux, but it is disabled and reads

*DX renderer not supported*, with a red note that Linux / macOS support may come later. The

stored backend is forced back to `Automatic`, so a config folder copied from a Windows

machine cannot push a dead setting onto a platform where it can never work.

## Languages

The interface ships with translation files for all 144 language codes bundled with

Minecraft 1.20.1. Major languages are translated by hand; the rest fall back to English

until a translation is contributed. `Direct3D 9` and `OpenGL` are product names and are

never translated.

## Building from source



```
# JDK 17 required
set GRADLE_USER_HOME=<your gradle home>
gradle build
```

The jar lands in `build/libs/`. Native Direct3D 9 code is reached through JNI; the Java

side is plain Fabric, no Mixin and no access widener.

## License

MIT.
