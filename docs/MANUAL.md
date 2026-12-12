# Brick Engine - Manual

The complete guide (the short overview is README.md in the engine folder).

A C++ game engine + editor with a Unity-style workflow.
OpenGL 3.3 - 4.6 (picked automatically for your GPU) with GLSL shaders, built with GCC + make, runs on Linux (Wayland first) and Windows.

| Unity | Brick Engine |
|---|---|
| GameObject / empty GameObject | **Brick** / **empty Brick** (no components) |
| Hierarchy | **Foundation Explorer** |
| MonoBehaviour (C#) | **Component** (C++) |
| `[SerializeField]` / public fields | fields listed in `Reflect()` |
| Rigidbody | **Dynamic Bone** |
| SkinnedMeshRenderer + bones | **Skinmesh** + **Skin Skeleton** (fed by a `.sf` Skinmesh Foundation) |
| Material asset | **Material** component (attached to a shader) |
| Standard shader | **Cornerstone** shader |
| RenderTexture | **Stream Texture** (`.stex`) |
| Unity Hub | the launcher you see when starting `BrickEditor` |
| `Debug.Log` | `Log::Info` (or plain `printf`) |
| Library/ | `tmp/` |

---

**Documentation:** open `docs/index.html` in any browser - guides, the full scripting API (C++ and Lua) and
everything below, as one small page (in the editor: the Documentation button / Help > Documentation / F1).

## 1. Build the editor (once)

**Linux**: the Linux download (`BrickEngine-Linux-<version>.zip`, made with `sh Tools/package_linux.sh`) is ready to
run: unzip it and start `build/BrickEditor`. To compile projects' C++ you need `g++` and `make`
(`sudo apt install g++ make`). Keep the editor inside the engine folder: it compiles projects against the
`Engine/`, `Tools/` and `ThirdParty/` folders around it.

To build the editor yourself:
```
sudo pacman -S base-devel gdb           # gdb = full memory dumps on crashes (optional)
cd Gameengine
make                                    # or: make release
./build/BrickEditor
```
Everything the build makes goes into `build/` (`build/BrickEditor` + `build/obj/`); `make clean` deletes it.
Fedora: `sudo dnf install gcc-c++ make`. Debian / Ubuntu: `sudo apt install build-essential`.
GLFW comes with the engine (`ThirdParty/glfw/linux-x64/libglfw.so.3`, X11 + Wayland - rebuild it with
`sh ThirdParty/glfw/build_linux.sh`) and is copied next to the editor, so games get it too. The editor uses Wayland on
a Wayland desktop and X11 on an X11 one (Project Settings can force X11).

**Windows**: nothing to install. Get the Windows download (`BrickEngine-Windows.zip`, made on Linux with
`sh Tools/package_windows.sh`), unzip it anywhere and run `BrickEngine\build\windows\BrickEditor.exe`.
The editor compiles your project's C++ with the engine's own compiler, `ThirdParty/toolchain/windows-x64` (GCC 16 for
Windows with make and a small shell - see `ThirdParty/toolchain/README.md`). Keep the editor inside the BrickEngine
folder: it finds the engine files (headers, `Tools/Project.mk`, the compiler) two folders up.
(Prefer your own MinGW, e.g. MSYS2? Set Project Settings > Scripting > Make Command to its `mingw32-make`.)
The compiler is ordinary Windows programs, so this also works when you run the Windows editor under Wine / Proton.

To make the Windows editor yourself (on Linux): `sudo apt install mingw-w64`, then `make TARGET=windows CONFIG=Release`
(-> `build/windows/BrickEditor.exe`); `sh ThirdParty/toolchain/get_windows_toolchain.sh` fetches the compiler it uses.
Keep the engine in a folder **without spaces** in its path (make doesn't like spaces).

**Windows editor from Linux** (cross-compile, optional): `sudo apt install mingw-w64` (Arch: `sudo pacman -S mingw-w64-gcc`),
then `make TARGET=windows` (or `make TARGET=windows CONFIG=Release`). It goes to `build/windows/`: `BrickEditor.exe`, its
export list `BrickEditor.def`, and the DLLs it needs. GLFW and Lua are compiled in from `ThirdParty/` - nothing else to install.
The Build window does this by itself the first time you build a Windows game.

Lua 5.4 is compiled into the editor from `ThirdParty/lua/src`, so it doesn't need to be installed.

**ffmpeg (videos and non-WAV sounds), optional but recommended**: the engine has its own small ffmpeg (LGPL, statically
linked, only the decoders it uses - a few MB). Build it once per OS; afterwards `make` copies it next to the editor and the
Build window bundles it into every game that has videos or non-WAV sounds, so players need nothing installed:
```
sudo apt install nasm                                   # Arch: sudo pacman -S nasm
git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git ThirdParty/ffmpeg/src
sh ThirdParty/ffmpeg/build.sh linux                     # -> ThirdParty/ffmpeg/bin/linux-x64/ffmpeg, ffprobe
sh ThirdParty/ffmpeg/build.sh windows                   # -> bin/windows-x64/ffmpeg.exe, ffprobe.exe (needs mingw-w64)
make
```
Without it a system ffmpeg is used (`sudo apt install ffmpeg`), but games then need ffmpeg installed on the player's PC.

## 2. Engine vs. project

The engine is installed once, in this folder. Each game is a separate **project** folder:

```
Gameengine/                 <- the engine (this folder)
  build/BrickEditor         the editor you run (made by `make`)
  Engine/                   core: Bricks, scenes, rendering, platform code
  Editor/                   the editor UI
  ThirdParty/               Dear ImGui, ImGuizmo, GLM, nlohmann/json, ufbx (FBX), stb_image
  Tools/Project.mk          how a project's C++ is compiled
  Templates/NewProject/     the new-project template - built into the editor by `make`
  build/Templates/          the editor's own copy, unpacked on its first start (see below)

MyGame/                     <- a project (anywhere you like)
  Assets/                   scenes, models (.obj/.fbx), textures, .sf / .stex files, C++ scripts
  Shaders/                  GLSL shaders (Cornerstone, Toon, Unlit) + Include/ files they share
  Plugins/                  component code: Mesh Renderer, Material, Camera, Light, Skinmesh,
                            Skin Skeleton, Dynamic Bone, colliders, physics, Brickgamelibs
  Log/                      Editor_<date>_<time>.log  (+ _crash.txt and a dump after a crash)
  tmp/                      compiled code, object files, scene backups, editor layout
  Project.brick             project settings - this is what makes a folder a project
```

**The project template travels with the editor.** `make` packs `Templates/NewProject` into the editor program
itself, so a downloaded `BrickEditor` / `BrickEditor.exe` on its own can still create projects: on its first start it
unpacks the template into a `Templates` folder next to itself (or `~/.config/BrickEngine/Templates` /
`%APPDATA%\BrickEngine\Templates` if it can't write there). You can edit that copy to change what new projects
start with. When a newer editor brings a changed template, the old folder is kept as `NewProject.old-<date>` and the
new one is unpacked. To change the built-in template itself, edit `Templates/NewProject` in the engine and run `make`.
(Compiling a project's C++ still needs the engine folder - its headers and `Tools/Project.mk`.)

**Engine versions.** Every project has an `EngineVersion.json`: the Brick Engine version that last updated its engine
files (the template's `Plugins/` and `Shaders/` files) plus a fingerprint of that template. When you open a project
made with another editor version, before anything is compiled, the editor compares the template's `Plugins/` and
`Shaders/` files with the project's and tells you how many files would be **overwritten**, how many **added** and
how many already match (*Show the files* lists them):
- **older project** (or one made before version stamps): *Update this project?*
- **newer project** (made with a newer editor): a warning that this editor is older, with the same counts.

Answers: **Yes** (copy this editor's files in and stamp the project), **Yes, and back up the old files** (the files
that get overwritten are copied to `Backups/Upgrade-<date>-from-<old>-to-<new>/` first), or **No** (open it as it
is; you're asked again next time). Your own files - anything not in the template, and everything in `Assets/` - are
never touched. If nothing differs, an older project is just stamped silently. The version number is
`BRICK_ENGINE_VERSION` in `Engine/Core/Version.h` - raise it when you release an editor whose project files changed.

Start `./build/BrickEditor` and use **New Project**, or open one directly with `./build/BrickEditor /path/to/MyGame`.

## 2b. The launcher

Starting `BrickEditor` without a project shows the launcher:

- **Projects** (left): your projects with their graphics API, display server, when they were last opened and whether
  they're trusted yet. Search box at the top. **Open** (or double-click), **Settings**, and **...** for *Show in File
  Manager* / *Remove from list* (the files stay).
- **New Project**: name + location, and *Settings for the new project* - every Project Settings page (graphics API,
  display server, product name, start scene, scripting, physics ...) so a project starts set up the way you want.
- **Open Folder**: any folder with a `Project.brick`. *Settings first* lets you look at and change its settings without
  opening it (no code of it runs).
- **Project Settings**: the settings of the project picked on the left, saved to its `Project.brick` as you change them.
- **Browse...** next to a folder field (Location, Folder, and the Build window's Output folder) opens your system's own
  folder window: Windows - Explorer's *Select Folder*; Linux - your desktop's folder picker (through the desktop portal,
  or zenity / kdialog). A Linux desktop that has none gets the editor's own small folder browser.
- **Documentation** (top right, and *Help > Documentation* / **F1** in the editor) opens this documentation - the
  scripting reference for C++ and Lua and these guides - in your web browser. It's built into the editor, so it always
  matches your version and works offline: the editor writes it to `BrickEngine/Docs/` in your user folder
  (`~/.config` / `%APPDATA%`) and opens that file.

If the project you open uses another graphics API or display server than the launcher is running with, the editor
starts again directly on that project, so the setting takes effect right away.

## 3. The editor

- **Left:** Foundation Explorer | **UI Layers** tabs. Foundation Explorer: every brick in the scene. Solid brick icon = has components, outline icon = empty brick.
  UI Layers: the scene's menus / HUD / world-space panels (see 4c) - their own object system, so they don't clutter the bricks.
  Drag a brick onto another to make it a child ("a brick under a brick"); drop on the top/bottom edge to reorder.
- **Middle:** Scene | Game tabs. Pressing **Play** switches to Game, **Stop** switches back.
- **Right:** Inspector | Scene Settings tabs. Inspector: Transform plus every component. Right-click a header for
  Reset / Remove / Copy / Paste. Scene Settings: the sky, ambient light, fog and baking for the open scene (see 5c).
- **Bottom:** Logs | Project | Animation Controller tabs (see 5e). Logs: red = errors (incl. compiler errors and `stderr`), yellow = warnings, white = info
  (`Log::Info`, `printf`, `std::cout`). Project = the file explorer (Assets, Plugins, read-only Engine API).
- **Middle** also has a **Code** tab: double-click any script/shader/header in Project to read it there.

Scene view: **WASD moves** the camera (Q/E down/up, Shift faster) while the view is focused or under the mouse.
**Middle-drag rotates** the scene around the point you're looking at, Shift+middle-drag pans, right-drag looks around,
the wheel zooms, F frames the selection.
Move / Rotate / Scale gizmo: keys **1** / **2** / **3** in the Scene view (or the toolbar buttons), **4** switches the
gizmo between **Global** (world axes) and **Local** (the brick's own axes); hold Ctrl while dragging to snap.
Ctrl+S save, Ctrl+Z/Y undo/redo, Ctrl+D duplicate, Del delete, F2 rename, Ctrl+P play/stop, Ctrl+R recompile.

Changes made while playing are thrown away on Stop (like Unity). The scene is also backed up to
`tmp/PlayModeBackup.scene` when you press Play, so a crashing script can't lose your work.

## 4. Scripts (C++)

Make one with **Project > Create > C++ Script**, or straight from a brick: **Add Component > Scripting > New C++ Script...**
(it's made in `Assets/Scripts/`, compiled, and added to the brick as soon as it has compiled). Or write it by hand in `Assets/`:

```cpp
#include "Engine.h"
using namespace BE;

class Spinner : public Component {
    BRICK_COMPONENT(Spinner)
public:
    float speed = 90.0f;
    void Reflect(Reflector& r) override { r.Field("Speed", speed); }   // shows in the Inspector, saved in the scene
    void Update(float dt) override { transform().rotation.y += speed * dt; }
};
REGISTER_COMPONENT(Spinner, "Scripts/Spinner")
```

Save it and the editor recompiles in the background (`make -f Tools/Project.mk`). Errors show up in Logs; if it
compiles, the new code is swapped in and your scene is kept. Lifecycle: `Awake`, `Start`, `FixedUpdate`, `Update`,
`LateUpdate`, `OnDestroy`, `OnCollisionEnter/Exit`, `OnTriggerEnter/Exit`.
If a script throws a C++ exception, it's logged with the brick and component name, and that component is switched off.

**Brickgamelibs** (in `Plugins/Brickgamelibs/`) is included automatically. It has helper functions for every component
and brick, Transforms included (`Transforms::`, `Comps::`, `BrickObjects::`, `MeshRenderers::`, `Cameras::`,
`Lights::`, `Bodies::`, `Colliders::`, `Bricks::`, `Timers::`, `Mathf::`, `Random::`, `Physics::`):
```cpp
Transforms::SetPosition(b, {0, 2, 0});   Transforms::Rotate(b, {0, 90 * dt, 0});   Transforms::SetParent(b, other);
MeshRenderers::SetColor(b, {1, 0, 0, 1});   Bodies::AddImpulse(b, {0, 5, 0});   Colliders::SetTrigger(b, true);
Brick* player = Bricks::Find("Player");
Brick* ball = Bricks::SpawnShape(Bricks::Sphere, {0, 5, 0}, Random::Color());
Bricks::Destroy(ball, 3.0f);
Timers::Every(0.5f, [this] { Shoot(); }, GetBrick());
RaycastHit hit; if (Physics::Raycast(origin, dir, 50.0f, hit)) { ... }
```

### Reaching everything inside a brick (C++ and Lua)

Every component lists its fields once, in `Reflect()`, so scripts can reach **every Inspector field of every component**
by the name shown in the Inspector: built-in components, your own C++ scripts, Lua scripts' props, list elements and
shader values. That includes fields the Inspector is hiding right now, like a point light's Spot Angle.

```cpp
Comps::SetField(b, "Light", "Type", "Spot");                        // dropdowns: option name or number
float h = Comps::Field<float>(b, "Spinner", "Bob Height");          // ANOTHER C++ script's field
Comps::SetField(b, "Orbiter", "speed", 90.0f);                      // a Lua script's prop (live while playing)
Comps::SetField(b, "Material", "u_Color", vec4(1, 0, 0, 1));        // shader values + textures
vec3 r = Comps::Field<vec3>(b, "SkinSkeleton", "Bones[3].Rotation");  // list element (C++ counts from 0)
int  n = Comps::Field<int>(b, "SkinSkeleton", "Bones");               // list length
Comps::SetField(b, "BoxCollider#2", "Is Trigger", true);            // the 2nd component of a type
Comps::SetField(b, "Transform", "Position", vec3(0, 2, 0));         // the built-in Transform
for (auto& name : Comps::Fields(b, "ParticleSystem")) Log::Info("%s", name.c_str());

// Lua scripts from C++ (Play mode)
Scripts::Call(b, "Orbiter", "Jump", { 5.0f });                      // call a function in Orbiter.lua
int score = Scripts::Get(b, "GameState", "score").AsInt();          // read a global
```
Lua has the same: `Comps.GetField / SetField / HasField / Fields` (list elements count from 1: `Bones[1].Rotation`;
a dropdown also returns its option's name: `local t, name = Comps.GetField(b, "Light", "Type")`).
A wrong name or type gives a clear message (C++: in Logs; Lua: an error with the line). Changing a shared material
gives that brick its own copy first. List lengths can't be changed from scripts (set the elements instead), and a C++
script's *functions* can't be called by name - only its fields.

## 4b. Lua scripts

Scripts can also be written in **Lua 5.4**, with **Brickgamelibs recreated for Lua**: the same tables and functions as
the C++ version. Project panel > Create > **Lua Script**, then drag the `.lua` file onto a brick (or Add Component >
Scripting > **Lua Script** and pick the file). See the sample `Assets/Scripts/Orbiter.lua`.

```lua
props = { speed = 90.0, target = BrickRef(), tint = color(1, 0.5, 0) }   -- Inspector fields, saved with the scene

function Start()
    print("Hello from " .. brick.name)                -- brick = the brick this script is on
end

function Update(dt)
    brick:Rotate(vec3(0, props.speed * dt, 0))         -- same as Transforms.Rotate(brick, ...)
    if Input.GetKeyDown(Key.Space) then
        local ball = Bricks.SpawnShape(Bricks.Sphere, brick:GetPosition() + vec3.up, props.tint)
        Comps.Add(ball, "DynamicBone")                  -- rigidbody
        Bodies.AddImpulse(ball, vec3(0, 5, 0))
        Bricks.Destroy(ball, 3)
    end
end
```

- Callbacks: `Awake`, `Start`, `Update(dt)`, `FixedUpdate(dt)`, `LateUpdate(dt)`, `OnDestroy`,
  `OnCollisionEnter(other)` / `Exit`, `OnTriggerEnter(other)` / `Exit`.
- Tables: `Transforms` `BrickObjects` `Comps` `Materials` `MeshRenderers` `Cameras` `Lights` `Bodies` `Colliders`
  `Scenes` `Skins` `Bricks` `Timers` `Physics` `UI` `Popups` `GameData` `GPU` `Mathf` `Random` `Input` `Key` `Log`, plus `vec2` `vec3` `vec4` `color`.
  Any component's Inspector field works too: `Comps.SetField(b, "Spinner", "Bob Height", 1.5)` (see
  "Reaching everything inside a brick" above). `Scenes.Set("Bloom Intensity", 1.5)` works even while Bloom is off.
- Lua-style differences: indices start at 1 (children, bones); "out" values are extra results
  (`local lo, hi = Colliders.GetWorldBounds(b)`); a destroyed brick's handle just stops doing anything (`b.valid`).
- Each script has its own globals. Share data through `Shared`, call another script with `Scripts.Get(b, "Orbiter")`,
  or put shared code in a module: `local helpers = require("Scripts.Helpers")` loads `Assets/Scripts/Helpers.lua`.
- **Save = reload**, even while playing. An error shows in Logs with the file and line, and that script pauses
  until you save a fix. A script stuck in an endless loop is stopped after 5 seconds.
- The bindings are normal C++ in `Plugins/Brickgamelibs/Lua/` - add your own functions there.

**What Lua scripts may do** (Project Settings > Scripting > **Lua Full System Access**, off by default): scripts can read
any file in the project, write data files in it (`Saves/settings.json`, `Assets/levels/1.json` ...) and keep save games in
`os.savefolder()` / `GameData.SaveFolder()` (your user folder, one per project). They can't run programs (`os.execute`,
`io.popen`), load native libraries or compiled bytecode, use `os.exit` / `os.getenv`, read or change files elsewhere on
the computer, or change `Plugins/`, `tmp/`, `Log/`, `Project.brick` or code files. That keeps a game's (or a mod's) Lua
from doing anything a game doesn't need. Turn the setting on if a script really needs more - it then has full access.

**Lua runtime:** Lua 5.4 is built into the editor (and games) from `ThirdParty/lua/src`, which comes with the engine, so
nothing needs installing. Without that folder, the editor loads the system's Lua 5.4 when the first Lua Script runs
(Arch: `sudo pacman -S lua54`, Fedora: `lua`, Ubuntu: `liblua5.4-0`, Windows: `lua54.dll` next to `BrickEditor.exe`).

## 4c. UI Layers (menus, HUD, panels in the 3D world)

UI is its **own object system**, separate from bricks: the **UI Layers** tab next to the Foundation Explorer.
Each scene has its own UI layers (saved in the .scene file, undo works, Play-mode changes are thrown away on Stop).

- **+ Layer**: a **Screen** layer (drawn over the Game view: menus, HUD) or a **World** layer (a flat panel placed in the
  3D scene: signs, in-game screens, health bars - 3D objects in front of it hide it).
- **+ Element** (or right-click > Add Child): **Panel**, **Text**, **Image**, **Button**, **Toggle**, **Slider**. Elements nest:
  drag one onto another to put it inside, onto the top/bottom edge of a row to reorder. Double-click or F2 renames,
  Ctrl+D duplicates, Del deletes, right-click > **Copy Path** gives the path scripts use.
- Select a layer or element and the **Inspector** shows it.
  - **Anchor**: which point of the parent it sticks to (a corner, an edge, the center, or Stretch to fill it with margins).
    **Position** moves it away from that point, in pixels, with y going down. A Top Right element at (-20, 20) sits 20 px in from that corner.
  - Images can be any picture or a **.stex**, so a camera stream or video can show up in the UI (minimaps).
  - Screen layers: **Scale With Screen Size** keeps the layout the same on any window size (designed at the Reference Resolution).
    **Sort Order**: higher layers draw on top and get clicks first.
  - World layers: Canvas Size (pixels), Pixels Per Unit, Position / Rotation, **Follow Brick** (stays with a brick),
    **Face Camera** (name tags), **Draw On Top**, Clickable. Their outline shows in the Scene view.
- **Game view, not playing**: click a screen-layer element to select it, drag it to move it, drag its orange corner to resize it.
- **Play mode**: buttons, toggles and sliders work with the mouse in the Game view, world layers too (aim at them).

From scripts (elements are found by path, in Play mode):
```cpp
UI::SetText(UI::Find("HUD/TopBar/Score"), "Score: " + std::to_string(score));
UI::OnClick(UI::Find("HUD/Pause"), [] { UI::ShowLayer("PauseMenu"); });
UI::OnValueChanged(UI::Find("Settings/Volume"), [](float v) { Sounds::SetVolume(music, v); });
if (!UI::IsPointerOverUI() && Input::GetMouseButtonDown(0)) Shoot();     // ignore clicks that landed on UI
UI::SetField(UI::Find("HUD/Title"), "Font Size", 48);                    // any Inspector field
UIElement* e = UI::Create("HUD", UIType::Text, "Combo");  UI::Destroy(e);
```
```lua
UI.SetText("HUD/TopBar/Score", "Score: " .. score)
UI.OnClick("HUD/Pause", function() UI.ShowLayer("PauseMenu", true) end)
UI.OnValueChanged("Settings/Volume", function(v) print("volume", v) end)
local id = UI.Find("HUD/Title")   -- a number; any UI function takes it or the path
```
No code needed for simple buttons: in the Inspector set **Event Brick** (a brick with a Lua Script) and **Event Function**
(`function OnPlay(name) ... end` in that script; toggles and sliders get `(name, value)` when they change).
Text uses the editor's font.

## 4d. Window Popups (a second window, a second play space)

A **Window Popup** component (Add Component > Windows > Window Popup) opens a **separate desktop window** in Play mode.
- **Scene** set: the window **plays that scene** next to the main one - its own bricks, camera, physics, scripts and UI
  layers. A second play space: settings, an inventory, a map, a debug panel ...
- **Scene** empty: the window shows **this same scene** through the chosen **Camera** (a second view of one world).
- Title, Size, Resizable, Always On Top, **Can Close** (the window's X), **Show UI** (the window scene's screen UI layers and
  their buttons work in it), **Open On Start**. The window scene's screen layers scale to the window
  (set their Reference Resolution to the window size).
- Edit the window's scene like any scene (double-click the .scene in the Project panel).

Scripts on both sides work together - neither needs the other's code:
```cpp
GameData::Set("volume", 0.8f);                         // any scene can write ...
float v = GameData::Value("volume", 1.0f);             // ... and read (with a fallback)
GameData::SaveToFile("Saves/settings.json");           // keep it between runs (LoadFromFile to read it back)
Popups::Toggle(b);  Popups::IsOpen(b);                 // the Window Popup on brick b
Brick* preview = Popups::FindIn(b, "Preview");         // a brick in the window's scene
Brick* player  = Popups::FindInMain("Player");         // from inside the window: the main scene
Popups::CloseThisWindow();                             // a Close button in the window's scene
```
Lua: the same `GameData.Set / Get(key, fallback) / SaveToFile / LoadFromFile / SaveFolder()` and `Popups.Toggle / IsOpen / FindIn /
FindInMain / CloseThisWindow`. Bricks found in the other scene work with every function (`Comps.SetField`, `Sounds` ...).
Lua's `Shared` table is shared too (one Lua state for the whole Play session).
Inside each scene, `Bricks::Find` / `Bricks.Find` look in that scene. A Window Popup's keyboard goes to the game
while its window has focus.

**Full screen instead of a window** (Project Settings > General > **Window Popups** = *Full screen*; Android games always
work this way, since a phone has one screen): the popup's scene **takes over the game's screen** and everything under it
**pauses** - the main scene, and older popups if one popup opens another. When it closes, the game carries on exactly where
it was. It closes the same ways (`Popups::Close`, `Popups::CloseThisWindow()` from a button in its scene) plus **Back** on
a phone / **Escape** on a PC when its *Can Close* is on. Its screen UI layers get the touches / mouse; a popup scene with
no camera (a menu that's only UI) gets a dark background. Size, Resizable and Always On Top don't apply. A same-scene popup
(no Scene) shows the paused world through its Camera - handy for a map. Pick Full screen on the PC to try how your popups
behave on a phone; if a desktop can't make a second window, the popup is shown full screen too.

**The sample scene shows it**: press Play and click **Open Settings** (top right). The window plays
`Assets/Scenes/SettingsWindow.scene` (camera, light, a preview cube and a UI layer with sliders, `SettingsWindow.lua`).
Its sliders write GameData; `SettingsLink.lua` on the "Settings Window" brick in the main scene applies them: the
Spinning Brick's speed, the TV's volume and fog. **Save** writes `Saves/settings.json`, loaded again on the next Play.

**Which graphics API / GPU is in use:** the window also shows "Running on OpenGL 4.6 / <your GPU>" top right. That's
`Assets/Scripts/GPUInfo.lua` on the "GPU Info" brick: put it on any brick, set its *Text Element* to a UI Text path, and it
writes the API and card there (and the details to the Logs). In your own code: `GPU::API()` ("OpenGL" / "Vulkan"),
`GPU::Version()`, `GPU::Name()`, `GPU::Type()`, `GPU::Driver()`, `GPU::IsVulkan()`, `GPU::Summary()` - Lua: `GPU.Summary()`
etc. It reports the device the engine is really drawing with, so it switches to Vulkan by itself once the game renders with Vulkan.
Scripts can also change the frame pacing while the game runs: `GPU::SetVSync(false)`, `GPU::SetFrameRateLimit(60)`
(0 = no limit) - Lua `GPU.SetVSync(false)`, `GPU.SetFrameRateLimit(60)`. In the editor, Stop puts the Project Settings
values back. The graphics API itself is picked when the game starts (Project Settings, or `--renderer=vulkan` /
`--renderer=opengl` on the game's command line).

## 5. Shaders, Materials and textures

Shaders live in the project's **`Shaders/`** folder. One `.glsl` file holds both stages (`#type vertex` / `#type fragment`)
and can `#include "Include/BrickVertex.glsl"` / `"Include/BrickLighting.glsl"` for the engine's shared code (skinning,
lights, soft shadows, tangent frames). The engine compiles **variants**: a Skinmesh gets the shader with `BE_SKINNED`
defined, so the same shader works on static and skinned meshes. Save a shader and it reloads instantly; a broken one turns
magenta and the error goes to Logs.

A **Material** component attaches to a shader. **Every uniform that doesn't start with `be_` shows up in the Material**:
numbers and colors (starting from the GLSL default, e.g. `uniform float u_Smoothness = 0.5;`) and every `sampler2D` becomes
a **texture slot** with a thumbnail (drag an image in). Blend Mode: Opaque / Cutout / Transparent, plus a **Transparency
Layer** to order see-through objects.

| Shader | What it does |
|---|---|
| `Cornerstone.glsl` | realistic (PBR): albedo, normal map, metallic + smoothness map, height map (parallax), emission, opacity, real-time soft shadows |
| `Toon.glsl` | cel shading: light bands, shadow tint, rim light, crisp highlight |
| `Unlit.glsl` | flat color / texture (screens, UI-like objects) |

Images: PNG, JPG, TGA, BMP, PSD, GIF (first frame), HDR, PIC, PNM. Shadows come from a Directional Light with
**Cast Shadows** on (strength, distance and softness are on the Light).

**Stream Texture (`.stex`)**: Project > Create > Stream Texture. Set a Camera's **Stream To** to it and that camera renders
into the file (at its own **Resolution** and **Frame Rate**) instead of the Game view; put the `.stex` in any Material
texture slot to show it live (monitors, security cameras, minimaps). The Game view also follows the main camera's
Resolution / Frame Rate (0 = fit the window / every frame).

**Frame rate of a `.stex`**: click the file and set **frameRate** (pictures per second, 0 = every frame). Every camera
streaming into it uses that, unless the camera's own **Frame Rate** isn't 0 - then the camera's wins. A video or GIF
(Animated Texture) playing into a `.stex` ignores it and always runs at the video's / GIF's own frame rate.
The sample `SecurityCam.stex` streams at 12 fps this way.

**Lights:** Directional (the sun, with soft shadows), Point (shines in every direction) and **Spot** (a cone).
Brick > Light > Spot Light, then rotate the brick to aim it - it shines along the brick's forward (the cone is drawn
in the Scene view). Spot Angle = how wide the cone is, Spot Softness = how soft its edge is. Up to 8 point + spot
lights light the scene at once. From scripts: `Lights::SetSpotAngle(b, 30.0f)` / Lua `Lights.SetSpotAngle(b, 30)`.

### Post processing

Scene Settings > **Use Post Processing**, then switch on effects: Anti-aliasing (FXAA), Sharpen, **Ambient Occlusion**,
**Depth of Field**, **Motion Blur**, **Bloom**, **Color Grading** (exposure, contrast, saturation, brightness, hue,
temperature / tint, color filter, looks: Black & White, Sepia, Invert, Night Vision, Warm, Cold, Faded Film),
**Split Toning**, **Chromatic Aberration**, **Lens Distortion**, **Vignette**, **Outline**, **Pixelate**, **Posterize**,
**Scanlines** and **Film Grain**. They apply to the Game view, stream cameras and the Scene view (toolbar: Post FX).
The effects are shaders in `Shaders/PostProcessing/` - edit them like any shader.
From scripts: `Scenes::SetBloom(true, 0.8f)`, `Scenes::Post()->vignetteIntensity = 0.5f;`
Lua: `Scenes.SetBloom(true, 0.8)`, or any setting by its name in the tab: `Scenes.Set("Bloom Intensity", 1.5)`.

### Material files (.mat)

Project > Create > **Material**, or **Save as Material File** on any Material in the Inspector. Drag a `.mat` onto bricks
(in the Scene view or the Foundation Explorer): they **share** it - one copy in memory, edit it (click the file, or on
any brick using it) and every brick changes. Bricks sharing a material are drawn one after another and the material is
only set up once for them. **Make Unique** stops sharing. A script that changes one brick's material gives that brick
its own copy (`Materials::SetFile` / `Materials::MakeUnique` to control it). Sample: `Assets/Materials/Gold.mat`.

### Blend modes
Opaque, Cutout (alpha test), Transparent, **Additive** (adds light: glows, fire, lasers - black = invisible) and
**Multiply** (darkens: shadows, stains - white = invisible). Works on any material, meshes included.

## 5f. Particle System

**Brick > Effects > Particle System** (or Add Component > Effects > Particle System). Particles shoot out along the
brick's **Up** (green line). Select the brick and it plays in the Scene view (its child particle systems too).

The Inspector shows it in **sections**. Main, Emission, Shape and Renderer are what every effect needs; every other
section is a feature you **switch on with its checkbox** only when you need it - switched-off sections cost nothing:

| Section | What it does |
|---|---|
| Main | duration, looping, prewarm, delay, start lifetime / speed / size / rotation / color (random between two values), gravity, Local or World space, max particles, play on start, what happens when finished |
| Emission | particles per second, per meter moved, **bursts** (time, count, repeats) |
| Shape | cone, sphere, hemisphere, box, circle, edge, point; radius, thickness, angle, arc, offset, random direction |
| Velocity / Limit Velocity / Inherit Velocity / Force over Lifetime | extra speed, orbit (whirlpools), radial, speed limit, drag, take the brick's movement, wind / buoyancy |
| Color over Lifetime / Color by Speed | color + fade (a list of color keys) |
| Size over Lifetime / Size by Speed | curves: linear, ease in/out, smooth, grow-then-shrink, or custom points |
| Rotation over Lifetime | spin |
| Noise | swirling turbulence (smoke, magic, embers) |
| Collision | bounce off a ground plane and/or the scene's colliders; lose life on hit, die when slow |
| Sub Emitters | on birth / death / collision, another Particle System emits there (fireworks!) |
| Texture Sheet Animation | flipbook frames from a grid image (whole sheet or one row, random start frame) |
| Lights | some particles become real point lights (the scene has 8 point/spot lights in total) |
| Trails | ribbons behind particles: lifetime, width curve, colors, stretch or repeat texture, own material |
| Renderer | the Particle Material, billboard / stretched / horizontal / vertical, sorting, transparency layer |

**Particle Materials (.pmat)** - Project > Create > Particle Material. The same thing as a `.mat`, but its own group,
made for particles: it starts with `Shaders/Particles/Unlit.glsl` and **Additive** blending. Drag one onto a particle
brick (or into Renderer > Particle Material). `Particles/Lit.glsl` is lit by the sun, lights and shadows (smoke, dust).
An empty "Particle Texture" slot draws a soft round dot. (You *can* put a .pmat on a normal brick - it just works like a .mat.)
Write your own particle shader with `Include/BrickParticles.glsl` (inputs and `BE_ParticleFinish` are explained in it).

The sample scene has a **Campfire** (fire + smoke + embers with trails and a flickering light), a **Fountain**
(gravity + collision) and **Fireworks** (rockets with trails that explode through a sub emitter).

From scripts (C++ Brickgamelibs, and the same in Lua):
`ParticleSystems::Play / Stop / Pause / Clear / Restart / Emit(b, 50) / EmitAt(b, pos, 50) / IsPlaying / IsAlive / Count`,
`SetEmissionRate / SetStartColor / SetStartSize / SetStartSpeed / SetStartLifetime / SetGravity / SetLooping / SetSimulationSpeed / SetMaterial`.

## 5a. The File Inspector (import settings)

Click any file in the Project panel and the **Inspector shows its settings**, saved next to it as `<file>.meta`:
- **Images**: preview, size in the file vs. on the GPU (and memory used), Filter (Smooth / Pixel Art), Wrap, Mipmaps,
  **Max Size**, **Compression** (None / Compressed ~4x smaller / 16-bit).
- **Models** (.obj/.fbx): Import Scale, Up Axis (Y / Z), Flip Faces, triangle count, size.
- **Sounds**: length, rate, a Listen button, Load Type (into memory / stream from disk), Volume.
- **Videos / GIFs**: resolution, fps, frames, length, sound or not.
- **.mat** files: the material itself. **.stex / .sf** and other JSON files: their values.
- Scenes, scripts, shaders: info + Open buttons.
Changing a setting reloads the file immediately.

## 5d. Video, GIF and Sound

- **Animated Texture** (Add Component > Media): plays a **video** (MP4, WEBM, MKV, MOV, AVI ...) or an animated **GIF**
  into a Stream Texture (.stex) - use the .stex in any Material, like a camera stream. Loop, Speed, Play On Start, and it
  previews in the editor. Drag a video/GIF onto a brick and everything is set up (Stream Texture, Material slot, Sound).
- **Sound**: **Sound Type** = **Stream** plays the soundtrack of an Animated Texture's video, in sync (a GIF or image has
  no sound - that's an error in the Inspector and Logs), or **Normal** plays a sound file (WAV, OGG, MP3, FLAC, M4A,
  OPUS ...). Volume, Loop, Play On Start, Spatial (3D) with Range. Pausing the game pauses sound.
- Scripts: `Sounds::Play(b)`, `Sounds::PlayOneShot("Assets/Media/Click.wav")`, `AnimatedTextures::Pause(b)` ... (Lua: `Sounds.Play(brick)`).
- Sound comes out through PipeWire/PulseAudio or ALSA (Linux) / waveOut (Windows). Videos and non-WAV sounds need
  **ffmpeg** - the engine's own (see 1. Build the editor; it's bundled with games) or an installed one. GIFs and WAVs don't.
- Samples: the TV (video + Sound Stream), the GIF Sign, and the Bouncy Ball's click (Sound Normal, `ClickOnHit.lua`).

## 5e. Animation

Two kinds of files, both made in the **Animation Controller** tab (bottom middle, next to Logs / Project):
- **Animation (.anim)** - values over time. Select a brick, **New Animation** (it gets an Animator), press **Record**,
  move the time cursor and change things: move / rotate / scale it (or bricks under it) in the Scene view, change any
  Inspector value, switch components on/off (e.g. a Skinmesh), pose Skin Skeleton bones, change material colors. Each
  change becomes a key. Or **+ Add Property** to pick a track by hand. Drag keys, double-click a row to add one,
  right-click a key to delete it, scrub the ruler, Play to preview (the pose is put back when you stop previewing).
- **Animation Controller (.controller)** - the Controller page: states (each plays an animation), **parameters**
  (Float, Int, Bool, Trigger) and **transitions** with conditions (`Speed > 0.1`, `Jump`) and/or an exit time, with a
  crossfade. Right-click the graph to add states, right-click a state for Make Transition / Set as Default. While
  playing, the current state is green and you can change parameters to test.
- **Animator** component (Add Component > Animation): a Controller, or a single Animation that loops.
  Scripts: `Animators::SetFloat(b, "Speed", 2)`, `Animators::SetTrigger(b, "Jump")`, `Animators::Play(b, "Idle", 0.2f)`;
  Lua: `Animators.SetTrigger(brick, "Jump")`.
- Sample: the **Animated Cube** (Idle bobs, spins and pulses its color; press **J** in the Game view or wait 3 s to Jump).

## 5b. FBX, Skinmesh and Skin Skeleton

`.fbx` files (binary or ASCII) work as static models in a Mesh Renderer, like `.obj`. For a **skinned** model:
right-click the `.fbx` in the Project window > **Create Skinmesh Foundation (.sf)**, then drag the `.sf` into the scene.
You get a brick with **Skinmesh** (draws it, bends it on the GPU) + **Skin Skeleton** (the foundation sends it the
skeleton: one long array of bones, each with local position / rotation / scale - edit any bone in the Inspector or from a
script and the mesh follows) + **Material**. The `.sf` file is small JSON: `model`, `importScale`, `maxWeightsPerVertex`.
From scripts: `Skins::SetBoneRotation(brick, "Arm", {0, 0, 45})`. See the sample `Assets/Models/Noodle.sf`.

## 5c. Scene Settings and the skybox

Each scene has one **Scene Settings** component. It lives on a hidden brick called "Scene Settings" (tick the small box
next to the Foundation Explorer search to see it) and you edit it in the **Scene Settings** tab next to the Inspector.
If a scene doesn't have one, that tab has an **Add Scene Settings** button; new scenes get one automatically.

- **Sky:** Skybox shader or a solid background colour. The default sky shader is `Shaders/Skybox.glsl`: top / horizon /
  ground colours, sun disc and glow (follows the Directional Light), moving clouds, stars, and an optional panorama
  image (any equirectangular picture). Every value shows up in the tab. Write your own sky shader the same way.
- **Ambient Light:** Flat colour, Gradient (sky / horizon / ground), or **Baked from the sky**.
- **Fog:** Off, Linear (start/end) or Exponential (density). "Match Horizon" uses the sky's horizon colour.
- **Baked:** baking renders the sky in 6 directions and stores the averaged sky / horizon / ground colours in the scene.
  With **Auto Bake** on it re-bakes whenever you change a setting; otherwise press **Bake Environment Lighting Now**.
  Shadow resolution (1024 / 2048 / 4096) is here too.

Cameras have **Clear With: Skybox / Solid Color**. From scripts: `Scenes::SetFog(...)`, `Scenes::SetAmbient(...)`,
`Scenes::BakeEnvironment()` (Brickgamelibs) - and **every** setting of the tab by its name: `Scenes::Set("Fog Density", 0.05f)`,
`Scenes::Get("Sky")`, `Scenes::Fields()` lists the names (Lua: `Scenes.Set`, `Scenes.Get`, `Scenes.Fields()`). Shaders get the fog and ambient light from `BE_ApplyFog` / `BE_AmbientLight`
in `Shaders/Include/BrickLighting.glsl`.

## 6. Project Settings (Edit > Project Settings)

General (Product / Company Name, Start Scene, **Window Popups**: separate windows or full screen, see 4d) · **Graphics** (see below) · **Memory** (how destroyed bricks are freed: Immediate / End of Frame / Incremental) ·
Physics (gravity, fixed timestep) · Scripting (compiler, make command, Debug/Release, extra flags, auto recompile) ·
**Linux** (Wayland or X11, X11 fallback) · **Windows** (DPI scaling, dark title bar) · **Android** (package name,
version code / name, orientation - see 6c). Saved in `Project.brick`.

### Graphics: the engine picks the best your GPU can do

Like a program that uses the newest CPU instructions your processor has, the renderer uses the newest graphics
features your card has - you don't need to know which versions your GPU supports.

| Setting | What it does |
|---|---|
| Graphics API | OpenGL (3.3 - 4.6) or Vulkan (1.1 - 1.3) - see "Vulkan" below |
| OpenGL / Vulkan Version | **Automatic** = the highest the card supports (tries 4.6, then 4.5 ... down to 3.3). Pick a lower one if a driver misbehaves; if the card can't do the one you picked, the next lower one is used. |
| Graphics Card | Automatic (the fast dedicated card on laptops with two), Power saving, High performance, or one specific card from the list. |
| GPU features | Anisotropic filtering, shader cache, fixed-size textures, GPU messages. Each is used only if **this card really has it** (checked one by one - makers can leave features out whatever the version number says); switch one off if it causes trouble. |
| VSync | frames in step with the screen's refresh (no tearing). Applies right away. Scripts: `GPU::SetVSync` |
| FPS Limit | the most frames per second in your game and in Play mode (0 = no limit) - saves power and keeps laptops cool. Applies right away. Scripts: `GPU::SetFrameRateLimit` |

The bottom of the Graphics page shows **Running on** (the version, card and features in use right now) and what Vulkan
your computer has.

**Apply:** graphics settings take effect when the editor starts (the window and GPU connection are made then), so the top
of the Graphics page lists what's *waiting for a restart* and has an **Apply (restarts the editor)** button. It saves,
closes the editor (asking "Save changes?" first if the scene changed - Cancel calls the restart off), starts it again on
the same project and reopens this page so you can check *Running on / Using*. VSync applies right away, no restart.
Switching **Graphics API** to Vulkan and pressing Apply restarts the editor on Vulkan - check *Running on* (it says
`Vulkan 1.x`), the Settings popup in the demo, or `GPU::API()`.

- **Shader cache**: compiled shaders are kept in your user folder (`~/.config/BrickEngine/Cache/ShaderCache`, Windows `%APPDATA%\BrickEngine\Cache\ShaderCache`), so the editor starts faster. A new driver = a new cache. (Not in the project: a project from someone else can't bring its own compiled shaders.)
- **Per-frame data in one buffer**: camera, sun, ambient, fog, shadows and the 8 point/spot lights go to the GPU once per
  view (`Shaders/Include/BrickFrame.glsl`, a uniform block) instead of once per object. Your shaders get it by including
  `Include/BrickVertex.glsl` / `Include/BrickLighting.glsl` as before. Shaders that declare the old plain `uniform` values
  still work (a slower path).
- **GPU messages**: driver errors/warnings appear in the Logs as `GPU: ...` (each one at most 3 times).
- **Graphics card on Linux**: uses `DRI_PRIME` (AMD/Intel/nouveau) or NVIDIA PRIME render offload. If you start the
  editor with those variables already set, yours win. **On Windows** it sets the same per-app preference as
  *Settings > System > Display > Graphics* (Power saving / High performance); NVIDIA/AMD control panel settings override it.

### Vulkan

The engine reaches the GPU through a **GraphicsDevice** (`Engine/Graphics/GraphicsDevice.h`): the window, starting and
showing frames, vsync and "which GPU" go through it, so the rest of the engine doesn't depend on one graphics API.

| Stage | What | Status |
|---|---|---|
| 1 | GraphicsDevice seam; OpenGL moved behind it (`OpenGLDevice.cpp`) | done |
| 2 | Vulkan device: GPU choice, device + queues, swapchain (rebuilt on resize / vsync change), 2 frames in flight, validation layer messages in the Logs (`VulkanDevice.cpp`) | done |
| 3 | Buffers, textures, render targets, runtime GLSL -> SPIR-V shaders (`VulkanGL.cpp`, `VulkanGLShader.cpp`) | done |
| 4 | Scene renderer on Vulkan: lighting, shadows, post-processing, particles, skinning, editor UI, popup windows (`VulkanGLDevice.cpp`) | done |
| 5 | Plugins / project code keep compiling and running on both | done - nothing to change |

**Turning it on:** *Project Settings > Graphics > Graphics API = Vulkan*, then **Apply**. The editor restarts on Vulkan:
the Scene and Game views, play mode, particles, shadows, post FX, the editor UI and Window Popups all draw with Vulkan.
To check: *Running on* at the bottom of the Graphics page, the demo's *Open Settings* popup ("Running on Vulkan 1.3"),
`GPU::API()` / `GPU.API()` in code, the `Renderer:` line in the Logs, or an overlay like MangoHud (`mangohud build/BrickEditor`).
For one run without changing the project: `build/BrickEditor <project> --renderer=vulkan` (or `opengl`).

**How it works:** the engine, the editor and your plugins call OpenGL-style functions (`glDrawElements`, `glBindTexture`
...) through one table of function pointers (`Engine/Graphics/GL.h`). On Vulkan that table is filled with
`VulkanGL.cpp`, which turns those calls into Vulkan: buffers, images, render passes, pipelines (cached), descriptor sets
and 2 frames in flight. So your code and plugins are the same for both APIs - no `#ifdef VULKAN` anywhere.

**Shaders stay GLSL.** The same `.vert` / `.frag` files run on both. On Vulkan they're compiled to SPIR-V when loaded by
**glslang** (Khronos' official GLSL compiler), which ships next to the editor as `libbrick_glslang.so` /
`brick_glslang.dll` - `make` copies it into `build/` from `ThirdParty/glslang/bin/`. Uniforms, uniform blocks, samplers,
`#include`s and `layout(location = N)` all work as written; the engine also converts OpenGL's depth range and handles
the other small differences between the two APIs for you.

If Vulkan can't start (no Vulkan driver, or the glslang library is missing), the editor **falls back to OpenGL**, says
why in the Logs, and the Graphics page shows a warning.

- **Needs** a Vulkan driver: Debian/Ubuntu `sudo apt install libvulkan1 mesa-vulkan-drivers` (NVIDIA's driver brings its own).
  For GPU messages also install `vulkan-validationlayers`.
- The engine doesn't link against Vulkan: it opens `libvulkan.so.1` / `vulkan-1.dll` when needed, so building the
  engine needs nothing extra, and PCs without Vulkan still run on OpenGL. The headers are in `ThirdParty/vulkan/`.
- *Shader cache*, *Fixed-size textures* and *GPU messages* are OpenGL options; on Vulkan the validation layer gives the
  GPU messages instead.
- Rebuilding the glslang library (only needed to update it): `ThirdParty/glslang/build_linux.sh` and, for Windows
  from Linux, `ThirdParty/glslang/build_windows.sh` (needs `git cmake g++`, plus `mingw-w64` for Windows).
- Environment overrides for testing drivers: `BRICK_VULKAN_VALIDATION=1` / `0` (force the validation layer on / off),
  `BRICK_VULKAN_DEVICE=<part of the GPU name>` (pick a GPU).
- **Performance counters:** start with `BRICK_VK_STATS=1 ./build/BrickEditor` and the Logs get a `Vulkan stats:` line every
  second: FPS, draws, render passes, buffer copies, texture uploads, waits for the GPU and new pipelines per frame. Useful
  to see what changes when something gets slow (press Play and compare). Turn the validation layer off while measuring
  (`BRICK_VULKAN_VALIDATION=0`) - it slows everything down a lot.

**Vulkan Test Window:** *Help > Vulkan Test Window* (or `build/BrickEditor --vulkan-test`) opens a small separate program
drawn with raw Vulkan (a scrolling brick wall and a spinning triangle) - handy to check a driver without opening a
project. Options: `--frames N` (quit after N frames; exit code 0 when there were no validation messages), `--no-vsync`.
Its shaders are `Tools/Shaders/VulkanTest.vert/.frag`; after editing run `Tools/Shaders/build_vulkan_test.sh` (needs
`glslang-tools`), which writes `Editor/VulkanTestShaders.inl`.

## 6a. Building a game (Build > Build Game..., Ctrl+B)

The **Build** window makes a standalone game from the project:

1. compiles Plugins + scripts in **Release** (into `tmp/GameBuild`, separate from the editor's own build),
2. packs `Assets/`, `Shaders/`, `Project.brick` and the compiled code into **`<Product Name>.brickpak`**,
3. copies the player (`<Product Name>`, the engine in game mode, debug info removed) and the libraries it needs
   (shader compiler, GLFW; Windows: the MinGW runtime DLLs) next to it, plus a `README.txt`.

**Target** picks the OS the game is for:

| Building on | Target | Needs | Notes |
|---|---|---|---|
| Linux | Linux (this PC) | make + g++ | |
| Linux | Windows (cross-compile with MinGW) | `sudo apt install mingw-w64` | the first build also makes the Windows player (`make TARGET=windows CONFIG=Release`, a few minutes); code goes to `tmp/GameBuildWindows` |
| Windows | Windows (this PC) | nothing | compiled with the engine's own compiler (`ThirdParty/toolchain/windows-x64`) |
| Windows | Linux | nothing - unless the project has its own C++ | uses the ready-made Linux player (`build/linux`) and the template's plugins and scripts already compiled for Linux (`build/linux/Prebuilt`). A project whose C++ differs from the template's (a new or changed `.cpp` in `Plugins/` or `Assets/`) needs WSL to compile that for Linux: `wsl --install`, then in Ubuntu `sudo apt install make g++ libglfw3-dev`. No AppImage from Windows (a folder / .zip instead). |

The default output folder is `Builds/Linux` or `Builds/Windows`. **Run the game** only shows for games made for the
OS you're on - test a Windows game made on Linux on Windows, or with Wine (the engine doesn't use Wine itself).
How it works: a Windows game's DLLs call the engine inside the game's `.exe`, so the Build window makes an import
library naming `<Product Name>.exe` from the player's export list (`dlltool`) and links the game code against it.

**What's bundled** (players install nothing): the shader compiler, GLFW, the MinGW C++ runtime DLLs (Windows), and the
engine's ffmpeg / ffprobe when the game has videos or non-WAV sounds (with `FFMPEG_LICENSE.txt` - ffmpeg is LGPL; if you
ship it, also say where its source is: FFmpeg 7.1.1 from ffmpeg.org). Only the graphics driver comes from the system.
If ffmpeg is needed but hasn't been built, the log says so and shows the command.

**.zip** (on by default for Windows games and Linux folder builds): *Also pack it into one .zip* puts
`<Product Name>-Windows.zip` (or `-Linux.zip`) in the output folder - the whole game in a `<Product Name>/` folder, one
file to send. Players unzip it and run the game. The loose files stay next to it so **Run the game** still works.

**Graphics API**: the game starts with the project's *Graphics API*. When that's OpenGL the Build window says so before
you build - players can still start the game with `--renderer=vulkan` (or `--renderer=opengl`), and the game's
`README.txt` tells them.

**Encryption** (*Protection > Encrypt the game files*): everything in the game's archive - assets, scenes, scripts, the
compiled code, even the file names - is encrypted (ChaCha20) with the project's key, `GameKey.brickkey` in the project
folder (made on the first encrypted build; keep it private - new projects' `.gitignore` leaves it out; *Make a new
key...* if it ever leaks). The game only starts when it gets the key, one of three ways:

| Choice | What players get |
|---|---|
| **Launcher** | `<Game>` / `<Game>.exe` is a small launcher with no window; the game itself is in `<Game>_Data/`. The launcher starts it with `--key <key>`, hides the console on Windows, passes on its own arguments (`--renderer=vulkan` ...) and waits until the game ends. It doesn't check anything yet - later it's where checking that the player owns the game goes. |
| **Key file** | `<Game>.brickkey` next to the game, which finds it by itself. Handy for testing. |
| **No key in the build** | nothing can open it until it's started with `--key-file <file>` or `--key <64 hex digits>` (your own launcher, a store ...). *Run the game* passes the project's key file for you. |

With the launcher or a key file, the key travels with the game: that stops people from simply unpacking or changing its
files, not a determined cracker (and a command line can be seen by other programs on the same PC). A game started
without its key, or with a wrong one, says so and stops. The launcher is `Tools/GameLauncher/Launcher.cpp`; `make` builds
it once and the Build window writes each game's key into a copy, so no compiler is needed for it.

**AppImage** (Linux games built on Linux, on by default): *Pack as one AppImage file* turns the game into a single
`<Product Name>-x86_64.AppImage` that runs on most Linux distributions (double-click or `./Game-x86_64.AppImage`).
It's the AppImage runtime (`ThirdParty/appimage/runtime-x86_64`, MIT) with a compressed image of the game folder
appended, so it needs `mksquashfs` while building: `sudo apt install squashfs-tools`. Players need FUSE (installed on
almost every desktop distro; otherwise `./Game.AppImage --appimage-extract-and-run`). Untick it to get a plain folder.
The game still needs a glibc as new as the build machine's - build on an older distro for the widest reach.

The output folder (default `Builds/Linux` in the project) is the whole game - zip it and send it. Run the game file;
it starts the *Start Scene* straight away in a full window, with Window Popups, UI layers, sound, Lua and C++ scripts
working as in Play mode. **Run the game** / **Open folder** appear after a build. *Product Name* (Project Settings >
General) names the game.

**The game streams from its archive.** Nothing of the game is unpacked to disk:
- the `.brickpak` is memory-mapped and each file is copied out only when the engine asks for it; afterwards its pages
  are handed back to the OS, so the archive doesn't sit in RAM (no read-ahead either),
- the game's code (`Code/Plugins`, `Code/GameScripts`) is loaded straight from memory (Linux: an in-memory file;
  Windows: a private temp folder, as Windows can't load a DLL from memory),
- videos / non-WAV sounds that ffmpeg decodes get an in-memory file too,
- every file in the archive has a checksum (damaged archives give an error, not a crash), and the whole archive can be
  **encrypted** (see below).

Press **F3** in the game to see how much of it is in memory: the archive size, how much has been loaded from it so
far, how much of the archive is in RAM right now, and the whole game's memory (also written to the game's log every
10 s). The game's saves and logs go to `~/.config/BrickEngine/Saves/<game>` (Windows `%APPDATA%\BrickEngine\Saves\<game>`);
paths like `Saves/settings.json` in scripts end up there.

Notes:
- Projects made before this version have `Plugins/Rendering/Material.cpp` / `Plugins/Scripting/LuaScript.cpp` that read
  only from the disk; the Build window offers to update them from the engine template (the old files are kept as `.bak`).
- The player is the editor program in game mode (it runs a game when `<its name>.brickpak` is next to it, or with
  `--play <archive>`), so build the editor with `make release` for smaller, faster games.
- Lua scripts in a game read the game's own files with `require` / `loadfile` (they come from the archive); `io.open`
  works on the save folder.

## 6b. Security

Games and projects are code, so the engine treats a project from someone else like a program from someone else:

- **Trust prompt.** The first time a project is opened on this PC, the editor asks *Do you trust this project?* before
  any of its code runs (C++ Plugins and scripts are compiled and loaded when a project opens). It lists how much code
  there is, and if the project brought ready-made compiled code (`tmp/Build`) it offers to delete it and rebuild from the
  source files, so what runs is what you can read. Projects you create, and the ones you'd opened before this check
  existed, are trusted automatically. The list is `~/.config/BrickEngine/trusted_projects.json`
  (`%APPDATA%\BrickEngine\...` on Windows); `--trust-project` on the command line vouches for the project given there.
- **Lua scripts** are limited to the project and a save folder unless you allow more (see "What Lua scripts may do" in 4b).
- **Build settings** (Compiler, Make Command, Extra Flags) may only contain program names and compiler flags - no
  `;` `|` `$` quotes and the like - and `make` / `ffmpeg` / `gdb` are always taken from the system, never from the
  project folder. On Windows the editor also never loads DLLs from the project folder.
- **Files the engine reads** (WAV, GIF, images, FBX, videos, scenes, UI layers) are checked for sizes and nesting
  limits, so a broken or hostile file gives an error message instead of a crash or using up all memory. Videos and sounds
  are decoded by ffmpeg as plain local files only (no web addresses or playlists pulling in other files).
- **Saves are all-or-nothing:** scenes, settings, materials and save games are written to a temporary file and then
  swapped in, so a crash or a full disk during a save keeps the previous version.
- **Opening files from the editor** ("Open Externally", double-click in the Project panel) never *runs* programs or
  scripts (`.exe`, `.bat`, `.sh`, `.desktop` ...): their folder opens instead.
- **The shader cache** is kept in your user folder, not the project, so a project can't hand the graphics driver its own
  pre-compiled shaders. Crash reports and memory dumps are only readable by you.
- **Compiled with hardening** (editor and project code): stack protection, bounds-checked containers (an out-of-range
  index stops with a crash report instead of corrupting memory), PIE / RELRO / non-executable stack, and on Windows
  ASLR + DEP. `make HARDEN=0` builds without, if you ever need to measure the difference (it's a few percent at most).

Built games can be encrypted (see *Encryption* in 6a). As with any engine, a project's C++ code itself can do anything
once you trust it, so only trust projects from people you trust.

## 6c. Android games (APK)

The Build window also makes Android games: **Target > Android (APK)**. It works the same on Linux and Windows and
needs no Java or Android Studio - the engine compiles, packs and signs the APK itself.

**First time: set up Android.** Press the **Set up Android...** button. The editor looks up Google's newest Android NDK (the
compiler for phones) and platform-tools (`adb`, to install on a phone), then shows **Google's Android SDK License**.
Read it; nothing is downloaded or built until you tick *I have read and agree* and press *Accept and download*. The
tools (about 1 GB to download, 2-3 GB unpacked) go to your user folder (`~/.config/BrickEngine/Android`, Windows `%APPDATA%\BrickEngine\Android`),
not the project, and are checked against Google's checksums. Your acceptance is recorded there; if Google changes the
license text, or another person uses the editor on that PC, the license is shown again before the next download or build.
The engine never ships Google's tools and never accepts the license for you.

In short, the license says: you may use the tools to make Android apps, and what you make is yours; you may not share,
sell or take apart the tools themselves; protect your players' data; Google gives no warranty.

**Then build.** Pick the phone type and a key:

| Choice | What it means |
|---|---|
| **ARM64** (`arm64-v8a`) | real phones and tablets - almost every Android device |
| **x86_64** | the Android emulator on a PC, Chromebooks |
| **Debug key** | made once per PC (`android-debug-key.pem` in the user folder). For testing on your own phone. |
| **Release key** | your own key file (*Make a release key...* makes `AndroidReleaseKey.pem` in the project; keep it private - an update of a published game must be signed with the same key, and nobody can sign updates for you if it's lost) |

The output is `Builds/Android/<Product Name>-arm64-v8a.apk` (or `-x86_64.apk`). With a phone connected by USB (USB
debugging on), **Install on phone** installs and starts it (`adb install`). Or copy the APK to the phone and open it
(allow "install unknown apps").

What the Build window does: compiles the engine and its shader compiler (glslang, from `ThirdParty/glslang/src`) for
Android once per phone type (`make -f Tools/Android.mk`, several minutes the first time; later builds only redo what
changed), compiles the project's Plugins + scripts with the NDK (`tmp/GameBuildAndroid/<abi>`), packs
the archive, and writes the APK: the game's archive (`assets/game.brickpak`, read straight from the APK, never unpacked),
the engine, the shader compiler, the C++ runtime, the game's code, a small manifest (*Project Settings > Android*:
package name, version, orientation) and `assets/LICENSES.txt`. It's signed with APK Signature Scheme v2.

Android games:
- need **Android 11 or newer with Vulkan** (practically every phone since 2020); there's no OpenGL on Android.
- start the *Start Scene* full screen; a touch acts as the left mouse button (`Input` mouse functions work), the Back
  button is `Escape`.
- show Window Popups full screen, pausing the game under them; Back closes the top one (see 4d).
- play videos and MP3 / OGG / M4A ... sounds with the phone's own decoders (there's no ffmpeg on a phone). Every phone plays
  **H.264 (AVC) MP4** with AAC sound; WebM (VP8/VP9) and others depend on the phone. Videos filmed upright are turned the
  right way like on the PC.
- have the project's Plugins and C++ scripts in one library (`libPlugins.so`): there's no script reloading on a phone,
  and as one library, objects a script makes (e.g. a ball with a Dynamic Bone) are recognised by the Plugins.
- save to the app's own storage (paths like `Saves/settings.json` work as on the PC).

Not yet on Android (later steps): coming back after the game was sent to the background (for now it closes, and starts
again when opened), multi-touch, the on-screen keyboard, encryption, an app icon, and
Google Play's AAB format.

## 7. Licenses

Third-party code and its licenses: see `THIRD_PARTY_LICENSES.md`. Most of it is permissive (MIT / zlib / BSD /
Apache-2.0 / public domain); FFmpeg is LGPL and the Windows compiler (GCC) is GPL - that file explains what that means
for you and for the games you ship.

## 8. Crashes and logs

Every editor session writes `Log/Editor_<date>_<time>.log`. If the engine crashes you also get, with the same name:
- `..._crash.txt`: what happened, a backtrace, and which library it was in (`GameScripts`/`Plugins` = your project code)
- Linux: `..._crash.core`, a full memory dump (needs `gdb`; only you can read it). Open it with `gdb build/BrickEditor Log/<name>_crash.core`, then type `bt`.
- Windows: `..._crash.dmp`, a minidump. Open it in Visual Studio or WinDbg.

## 8b. The icon

The brick-with-a-cord icon is drawn by `Tools/make_icon.py` (pixel art at 16 and 32 px, scaled up without smoothing).
Change it there, run `python3 Tools/make_icon.py` (needs Pillow), then `make`. It writes `Editor/Icons/` and
`Engine/Platform/WindowIcon.h`.
- **X11 and Windows:** the icon is built into the editor and set on the window (title bar + taskbar). On Windows it's
  also inside `BrickEditor.exe` (Explorer, shortcuts).
- **Wayland:** programs can't set their own window icon there - the desktop looks it up by the window's app id
  (`brick-editor`). So on Linux the editor keeps `~/.local/share/applications/brick-editor.desktop` and
  `~/.local/share/icons/hicolor/*/apps/brick-editor.png` up to date (no sudo). That also puts **Brick Engine** in your
  app menu. Some docks only pick it up from the editor's second start. Whether a Wayland title bar shows an icon at
  all depends on the desktop (GNOME-style title bars never do).

## 9. Where the code is OS-specific

Everything that differs between Linux and Windows is in `Engine/Platform/Linux/` and `Engine/Platform/Windows/`
(library loading, running make, opening files, crash handling, window system). The Makefile only compiles the folder for
the OS you build on. Android has `Engine/Platform/Android/` (start-up, a small GLFW replacement for touch and the
window, AAudio sound) and is compiled by `Tools/Android.mk`; the editor's Android tools (SDK download, APK writer and
signing) are in `Editor/Android/`.

## Status / known limits (first version)

- Vulkan runs the whole editor and game through an OpenGL-style layer (see "Vulkan" above). It's new: if something
  looks different from OpenGL, switch the project back to OpenGL and tell us what it was. Compute shaders, program
  binaries and GPU-side debug labels are OpenGL-only for now.
- Physics is a small, simple solver: boxes are axis-aligned and there's no rotational physics. Swap `PhysicsSystem.cpp` for Jolt/Bullet later.
- MeshCollider uses the mesh's bounding box.
- FBX: meshes + skin + skeleton are imported; FBX animations/takes and embedded textures aren't yet (pose bones from scripts).
- Toon shader has no outline pass yet.
- Only the directional light casts shadows; point and spot lights don't (yet).
- The game player is the editor program in game mode.
- Windows has only been tested on a few PCs (and under Wine / Proton) so far.
- Building a Linux game on Windows needs WSL when the project has its own C++ code.
- Android is new: see the end of 6c for what isn't there yet.
- Modules loaded with `require` don't hot-reload (the scripts that use them do). A system Lua (used only without
  `ThirdParty/lua/src`) must be 5.4 exactly.

## License

Brick Engine is under the **MIT License** (`LICENSE`, Copyright (c) 2026 Lumine). Games you make with it are yours:
any license, free or paid, open or closed. Built games get a `LICENSES.txt` with the engine's license and the
credits of the libraries inside them - keep it with the game. Details, including FFmpeg's conditions:
`THIRD_PARTY_LICENSES.md`.
