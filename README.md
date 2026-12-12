# Brick Engine 1.0.0

A C++ game engine and editor for **Linux** and **Windows** that also builds **Android** games. Vulkan or OpenGL,
scripts in **C++** or **Lua**.

- **Full guide:** [`docs/MANUAL.md`](docs/MANUAL.md)
- **Scripting reference (C++ and Lua) + guides:** the **Documentation** button in the editor (Help > Documentation /
  F1), or `docs/index.html`

## Minimum system requirements (the editor)

| | Minimum |
|---|---|
| Memory | 4 GB RAM |
| Processor | 64-bit dual-core, 4 GHz, 2 threads |
| Graphics | a GPU with **OpenGL 3.3** or **Vulkan 1.1** |

## Games you make

Games run on low-end devices too, as long as the project's settings are tuned for them (Project Settings >
Graphics: shadows, post effects, resolution, FPS limit). All they really need is a GPU with **OpenGL 3.3** or
**Vulkan 1.1**. Android games need **Android 11 or newer with Vulkan 1.1**.

## Software requirements

**Linux** - 64-bit, **glibc 2.38 or newer** (Debian 13, Ubuntu 24.04, Fedora 39 or newer - on older systems, compile
it from source), a Wayland or X11 desktop and your GPU's driver (Mesa or NVIDIA).
To compile your project's C++: `g++` and `make` (`sudo apt install g++ make`).
Optional: `curl` (Android setup), `zenity` (folder windows on desktops without their own picker).

**Windows** - Windows 10 or 11, 64-bit, and your GPU's driver. Nothing else: the C++ compiler comes with the
editor. It also runs under Wine / Proton.

**Android games** - the editor downloads Google's Android tools for you, after you've read and accepted Google's
license.

## Coming from Unity or Roblox?

| Unity | Roblox | Brick Engine |
|---|---|---|
| GameObject | Part / Model | **Brick** |
| Hierarchy | Explorer | **Foundation Explorer** |
| Inspector | Properties | **Inspector** |
| Scene | Workspace / place | **Scene** |
| MonoBehaviour (C#) | Script (Luau) | **C++ script** or **Lua script** (Lua 5.4) |
| Rigidbody | Unanchored part | **Dynamic Bone** |
| RenderTexture | - | **Stream Texture** |
| Unity Hub | Roblox Studio start page | the launcher you see when starting `BrickEditor` |
| `Debug.Log` | `print` | `Log::Info` / `print` |

```lua
function Start()
    print("Hello from " .. brick.name)      -- brick = the brick this script is on
end
function Update(dt)
    brick:Rotate(vec3(0, 90 * dt, 0))       -- spin 90 degrees a second
end
```

## Compiling from source

Keep the engine in a folder **without spaces** in its path.

```
# Linux editor   (Debian / Ubuntu: sudo apt install build-essential libglfw3-dev)
make CONFIG=Release            # -> build/BrickEditor

# Windows editor, compiled on Linux   (sudo apt install mingw-w64)
make TARGET=windows CONFIG=Release            # -> build/windows/BrickEditor.exe
```

Optional extras, each with its own script: the engine's own ffmpeg (`sh ThirdParty/ffmpeg/build.sh linux|windows`),
GLFW with Wayland (`sh ThirdParty/glfw/build_linux.sh`), the compiler the Windows editor ships with
(`sh ThirdParty/toolchain/get_windows_toolchain.sh`), and the ready-to-share downloads (`sh Tools/package_linux.sh`,
`sh Tools/package_windows.sh`).

## License

**What you make is yours.** Your code, your assets and scenes, and the games you build or compile with Brick Engine
belong to you: sell them, keep them closed-source, use any license you like - no fees, no royalties.

**Only the editor and the engine itself are MIT-licensed** ([`LICENSE`](LICENSE), Copyright (c) 2026 Lumine).
A built game contains parts of the engine and some open-source libraries, so the Build window puts a
`LICENSES.txt` next to every game with their license texts - keep it with your game. The libraries and their
licenses: [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).
