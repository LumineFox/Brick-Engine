// =============================================================================
//  ProjectSettings.h  -  Edit > Project Settings.  Saved to
//  the project file Project.brick (JSON - commit it to git).
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include <string>
#include <vector>

namespace BE {

enum class GraphicsAPI   { OpenGL = 0, Vulkan = 1 };
enum class LinuxDisplay  { Wayland = 0, X11 = 1 };
enum class BuildConfig   { Debug = 0, Release = 1 };

struct ProjectSettings {
    // ---- General ----
    std::string productName = "My Brick Game";
    std::string companyName = "DefaultCompany";
    std::string startScene  = "Assets/Scenes/Main.scene";

    // ---- Graphics ----
    GraphicsAPI graphicsApi = GraphicsAPI::OpenGL;   // shaders are always GLSL
    int         openglVersion = 0;       // 0 = Automatic (highest the GPU has), else a fixed one (see OpenGLVersions)
    int         vulkanVersion = 0;       // 0 = Automatic, 1 = 1.3, 2 = 1.2, 3 = 1.1
    std::string graphicsCard;            // "" = Automatic; see GraphicsCardChoice in Graphics/GpuCaps.h
    bool        gpuMessages = true;      // GPU errors / warnings in the Logs (OpenGL 4.3+)
    // Newer GPU features are used automatically when the card has them; switch one off if a driver misbehaves
    bool        useAnisotropic = true, useShaderCache = true, useTextureStorage = true;
    bool        vsync = true;
    // OpenGL versions to try, highest first: Automatic tries them all, a fixed choice starts there
    static const std::vector<std::pair<int, int>>& OpenGLVersions();

    // ---- Memory ("garbage collection") ----
    int destroyMode = 1;            // 0 Immediate, 1 End Of Frame, 2 Incremental  (see Scene.h)
    int incrementalBudget = 64;     // bricks freed per frame in Incremental mode

    // ---- Physics ----
    vec3  gravity { 0.0f, -9.81f, 0.0f };
    float fixedTimestep = 0.02f;    // 50 physics steps per second
    int   maxFixedSteps = 8;

    // ---- Scripting (C++ in Assets/) ----
    std::string compiler    = "g++";
    std::string makeCommand;        // empty = platform default ("make" / "mingw32-make")
    BuildConfig scriptConfig = BuildConfig::Debug;
    std::string extraFlags;         // e.g. "-Wall -Wextra"
    bool        autoRecompile = true;   // recompile when a script file changes

    // ---- Linux only ----
    LinuxDisplay linuxDisplay = LinuxDisplay::Wayland;
    bool         allowX11Fallback = true;   // use X11/XWayland if no Wayland session

    // ---- Windows only ----
    bool windowsScaleToMonitor = true;   // scale window + UI by monitor DPI
    bool windowsDarkTitleBar = true;

    // Sections (used by the settings window and the JSON file)
    void ReflectGeneral(Reflector& r);
    void ReflectGraphics(Reflector& r);
    void ReflectMemory(Reflector& r);
    void ReflectPhysics(Reflector& r);
    void ReflectScripting(Reflector& r);
    void ReflectLinux(Reflector& r);
    void ReflectWindows(Reflector& r);
    void ReflectAll(Reflector& r);

    // Graphics settings take effect when the editor starts (the window and GPU are made then).
    // MarkGraphicsInUse() remembers the ones it started with; GraphicsChangesWaiting() names the
    // settings that differ now, i.e. what Apply (restart) would change. vsync applies right away.
    void MarkGraphicsInUse() const;
    std::vector<std::string> GraphicsChangesWaiting() const;

    bool Load(const std::string& path = "Project.brick");
    bool Save(const std::string& path = "Project.brick");
    std::string EffectiveMakeCommand() const;

    static ProjectSettings& Get();   // the one global instance

    // ---- Scripting (Lua) - kept last so Plugins compiled before it was added still line up ----
    // Off: Lua scripts can read the project + save folder and write saves, but can't run programs,
    // load native libraries / compiled bytecode or touch the rest of the computer. On: everything.
    bool luaSystemAccess = false;

    // ---- Graphics: frame rate cap (kept here at the end for the same reason) ----
    int frameRateLimit = 0;         // frames per second in games and Play mode, 0 = no limit (scripts: GPU::SetFrameRateLimit)

    // ---- Android (games built as an APK) - also kept at the end ----
    std::string androidPackage;     // the app id, e.g. com.mycompany.mygame ("" = made from Company + Product Name)
    int         androidVersionCode = 1;      // raise it for every version you publish
    std::string androidVersionName = "1.0";
    int         androidOrientation = 0;      // 0 landscape, 1 portrait, 2 follows the phone
    void ReflectAndroid(Reflector& r);
    std::string AndroidPackage() const;      // androidPackage, or one made from the company and product names

    // ---- Window Popups (General) ----
    int  popupMode = 0;             // 0 separate desktop windows, 1 full screen (pauses the game under it; always on Android)
    bool PopupsFullScreen() const;  // what's used on this system
};

} // namespace BE
