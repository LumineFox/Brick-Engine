// =============================================================================
//  Project.h  -  Creating and opening projects.
//
//  The ENGINE (this Gameengine folder: editor, core, build rules) is installed
//  once.  Each GAME is a project folder somewhere else:
//
//      MyGame/
//        Assets/        scenes, models, textures, C++ scripts
//        Shaders/       GLSL shaders (+ Include/ files they share)
//        Plugins/       component code (Mesh Renderer, Material, Camera, physics ...)
//        Log/           Editor_<date>_<time>.log  (+ _crash.txt / dump on a crash)
//        tmp/           compiled Plugins + scripts, scene backups, editor layout
//        Project.brick  project settings (open this folder in the editor)
// =============================================================================
#pragma once
#include <string>
#include <vector>

namespace BE {
struct ProjectSettings;
namespace Project {
    // Where the engine is installed (folder of the BrickEditor executable)
    void               SetEngineDirectory(const std::string& dir);
    const std::string& EngineDirectory();
    // The new-project template folder. It's built into the editor and unpacked on first use to Templates/ next to
    // the editor (or, if that folder isn't writable, to UserConfigDirectory()/Templates). A newer editor with a
    // changed template moves the old folder aside (NewProject.old-<date>) and unpacks its own.
    std::string        TemplateDirectory();
    const unsigned char* EmbeddedTemplate(size_t& size);   // the built-in copy (a tar archive)

    bool IsProjectFolder(const std::string& dir);

    // Makes <parentDir>/<name> from Templates/NewProject. Returns the new folder.
    // settings: the new project's Project.brick (from the launcher); nullptr = defaults
    bool Create(const std::string& parentDir, const std::string& name, std::string& outDir, std::string& error,
                const ProjectSettings* settings = nullptr);

    // Switches the working directory to the project, loads Project.brick,
    // starts the session log in Log/ and installs crash reporting.
    bool Open(const std::string& dir, std::string& error);

    // A built game: no project folder. The "project folder" is the player's save folder
    // (<user config>/Saves/<game>): logs, save files and anything scripts write go there, while the
    // game's own files come from its archive. Trusted (it's the game you chose to run).
    bool OpenGame(const std::string& gameName, std::string& error);

    bool               IsOpen();
    const std::string& Directory();
    std::string        Name();
    const std::string& SessionStem();   // "Log/Editor_2026-12-05_16-41-03"

    // ---- Trust ----
    // A project contains code (C++ Plugins, Lua scripts) that runs as soon as it's loaded, so a
    // project from someone else is only loaded after you say you trust it (like VS Code / Unity).
    // Projects you create here, and the ones you had opened before this check existed, are trusted.
    bool IsTrusted(const std::string& dir);
    void Trust(const std::string& dir);
    bool Trusted();          // the open project
    void TrustCurrent();

    std::vector<std::string> RecentProjects();
    void AddRecent(const std::string& dir);
    void RemoveRecent(const std::string& dir);
}
}
