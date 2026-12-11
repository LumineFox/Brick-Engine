// Build window (Build > Build Game...): makes a standalone game from the project.
//
//   1. compiles Plugins + scripts in Release (tmp/GameBuild, separate from the editor's Debug build)
//   2. packs Assets/, Shaders/, Project.brick and the compiled code into <Game>.brickpak
//   3. copies the player (the engine in game mode - it runs a game when a .brickpak with its name sits next
//      to it) plus the libraries it needs into the output folder
//
// Targets: this computer's OS, or the other one -
//   Linux -> Windows: MinGW (sudo apt install mingw-w64). The Windows player is build/windows/BrickEditor.exe
//                     (made with "make TARGET=windows", or by the first Windows build here).
//   Windows -> Linux: WSL with g++, make and libglfw3-dev inside it. The Linux player is build/linux/BrickEditor.
//
// Bundled with every game so it runs with nothing installed: the shader compiler, GLFW, the MinGW runtime
// (Windows) and - when the game has videos or non-WAV sounds - the engine's small ffmpeg / ffprobe
// (ThirdParty/ffmpeg/bin, made by ThirdParty/ffmpeg/build.sh).
// Linux games can be packed into one <Game>-x86_64.AppImage: the AppImage runtime (ThirdParty/appimage) with a
// squashfs image of the game folder appended (needs mksquashfs: sudo apt install squashfs-tools).
//
// The archive is read on demand from memory when the game runs and its code is loaded from memory,
// so nothing of the game is unpacked to disk - ready for encryption later (entry flags are reserved).
#include "EditorApp.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Project/GameModule.h"
#include "Platform/Platform.h"
#include "Scripting/LuaApi.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include "Platform/WindowIcon.h"
#include "Media/Media.h"
#include "imgui.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <map>
#include <ctime>
#include <sstream>
#include <cctype>
#include <thread>
#include <algorithm>

namespace fs = std::filesystem;

namespace BE {

namespace {
    const char* kSteps[] = { "", "Compiling the game code (Release)", "Packing the game archive", "Copying the player + libraries", "Done" };

    std::string GameFileName()
    {
        std::string name = ProjectSettings::Get().productName;
        if (!Files::CheckFileName(name).empty()) name = Project::Name();
        if (!Files::CheckFileName(name).empty()) name = "Game";
        return name;
    }

    // Project files that go into the archive: everything in Assets/ and Shaders/ except C++ sources
    // (they're compiled into the game code) and hidden files, plus Project.brick
    std::vector<std::pair<std::string, std::string>> CollectFiles(unsigned long long& bytes)
    {
        std::vector<std::pair<std::string, std::string>> files;
        bytes = 0;
        std::error_code ec;
        for (const char* root : { "Assets", "Shaders" }) {
            for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                 it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                std::string name = it->path().filename().string();
                if (!name.empty() && name[0] == '.') { if (it->is_directory(ec)) it.disable_recursion_pending(); continue; }
                if (!it->is_regular_file(ec)) continue;
                std::string ext = it->path().extension().string();
                if (ext == ".cpp" || ext == ".cc" || ext == ".h" || ext == ".hpp" || ext == ".o" || ext == ".d" || ext == ".saving") continue;
                std::string rel = it->path().lexically_normal().generic_string();
                files.push_back({ rel, rel });
                bytes += it->file_size(ec);
            }
        }
        files.push_back({ "Project.brick", "Project.brick" });
        bytes += fs::file_size("Project.brick", ec);
        return files;
    }

    // Plugins copied from an older engine template read their files straight from the disk, so a built
    // game (whose files are in its archive) couldn't find materials / Lua scripts.
    std::vector<std::string> OutdatedPlugins()
    {
        std::vector<std::string> out;
        for (const char* f : { "Plugins/Rendering/Material.cpp", "Plugins/Scripting/LuaScript.cpp" }) {
            std::string text;
            if (Files::ReadAll(f, text) && text.find("Files::ReadAll") == std::string::npos) out.push_back(f);
        }
        return out;
    }

    bool CopyFile(const std::string& from, const std::string& to, std::string& error)
    {
        return Files::Copy(from, to, error);  // not std::filesystem's: see Files.h
    }

    // Does the game need ffmpeg? (videos and sounds other than WAV / GIF, which the engine reads itself)
    bool NeedsFfmpeg(const std::vector<std::pair<std::string, std::string>>& files)
    {
        auto listed = [](const char* list, const std::string& ext) {
            std::string l = std::string(list) + ";";
            return !ext.empty() && l.find(ext + ";") != std::string::npos;
        };
        for (auto& f : files) {
            std::string ext = fs::path(f.first).extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".wav" || ext == ".gif") continue;
            if (listed(Media::AudioExtensions(), ext) || listed(Media::AnimationExtensions(), ext)) return true;
        }
        return false;
    }

    // A PNG of RGBA pixels (stored, not compressed - it's only the 64x64 icon)
    std::string MakePng(const unsigned char* rgba, int w, int h)
    {
        auto crc = [](const std::string& d) {
            unsigned c = 0xFFFFFFFFu;
            for (unsigned char b : d) { c ^= b; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
            return c ^ 0xFFFFFFFFu;
        };
        auto be32 = [](unsigned v) { std::string r(4, 0); for (int i = 0; i < 4; ++i) r[i] = (char)(v >> (24 - 8 * i)); return r; };
        auto chunk = [&](const char* type, const std::string& data) {
            std::string td = std::string(type, 4) + data;
            return be32((unsigned)data.size()) + td + be32(crc(td));
        };
        std::string raw;
        for (int y = 0; y < h; ++y) { raw += '\0'; raw.append((const char*)rgba + (size_t)y * w * 4, (size_t)w * 4); }
        std::string z = "\x78\x01";                         // zlib header, stored blocks
        unsigned a = 1, b = 0;
        for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
        for (size_t p = 0; p < raw.size(); p += 65535) {
            size_t n = std::min<size_t>(65535, raw.size() - p);
            z += (char)(p + n >= raw.size() ? 1 : 0);
            z += (char)(n & 0xFF); z += (char)(n >> 8); z += (char)(~n & 0xFF); z += (char)((~n >> 8) & 0xFF);
            z.append(raw, p, n);
        }
        z += be32((b << 16) | a);
        std::string ihdr = be32(w) + be32(h) + std::string("\x08\x06\x00\x00\x00", 5);
        return std::string("\x89PNG\r\n\x1a\n", 8) + chunk("IHDR", ihdr) + chunk("IDAT", z) + chunk("IEND", "");
    }

    // ---- .zip writer (deflate with the fixed Huffman codes + LZ77; any unzip / Windows Explorer opens it) ----
    unsigned Crc32(const std::string& d)
    {
        static unsigned table[256];
        static bool ready = false;
        if (!ready) {
            for (unsigned i = 0; i < 256; ++i) { unsigned c = i; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); table[i] = c; }
            ready = true;
        }
        unsigned c = 0xFFFFFFFFu;
        for (unsigned char b : d) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    std::string Deflate(const std::string& in)
    {
        std::string out;
        out.reserve(in.size() / 2);
        unsigned long long bits = 0; int count = 0;
        auto put = [&](unsigned v, int n) {                // n bits of v, LSB first
            bits |= (unsigned long long)v << count; count += n;
            while (count >= 8) { out += (char)(bits & 0xFF); bits >>= 8; count -= 8; }
        };
        auto putCode = [&](unsigned code, int n) {          // Huffman codes go MSB first
            unsigned r = 0;
            for (int i = 0; i < n; ++i) r |= ((code >> i) & 1u) << (n - 1 - i);
            put(r, n);
        };
        auto lit = [&](unsigned v) {
            if (v < 144) putCode(0x30 + v, 8);
            else if (v < 256) putCode(0x190 + v - 144, 9);
            else if (v < 280) putCode(v - 256, 7);
            else putCode(0xC0 + v - 280, 8);
        };
        static const unsigned short lenBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
        static const unsigned char  lenExtra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
        static const unsigned short distBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
        static const unsigned char  distExtra[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
        put(1, 1); put(1, 2);                              // the last block, fixed codes
        const size_t n = in.size(), window = 32768;
        const unsigned char* d = (const unsigned char*)in.data();
        std::vector<int> head(1 << 16, -1), prev(window, -1);
        auto hash = [&](size_t i) { return (unsigned)(((d[i] << 8) ^ (d[i + 1] << 4) ^ d[i + 2]) & 0xFFFF); };
        auto insert = [&](size_t i) { if (i + 2 < n) { unsigned h = hash(i); prev[i % window] = head[h]; head[h] = (int)i; } };
        size_t i = 0;
        while (i < n) {
            int bestLen = 0, bestDist = 0;
            if (i + 2 < n) {
                int cand = head[hash(i)], chain = 48;
                size_t maxLen = std::min<size_t>(258, n - i);
                while (cand >= 0 && i - (size_t)cand < window && chain-- > 0) {
                    size_t l = 0;
                    while (l < maxLen && d[cand + l] == d[i + l]) ++l;
                    if ((int)l > bestLen) { bestLen = (int)l; bestDist = (int)(i - cand); if (l == maxLen) break; }
                    int nx = prev[cand % window];
                    if (nx >= cand) break;                     // the slot was reused by a newer position
                    cand = nx;
                }
            }
            if (bestLen >= 3) {
                int c = 0; while (c < 28 && lenBase[c + 1] <= bestLen) ++c;
                lit(257 + c); put(bestLen - lenBase[c], lenExtra[c]);
                int dc = 0; while (dc < 29 && distBase[dc + 1] <= bestDist) ++dc;
                putCode(dc, 5); put(bestDist - distBase[dc], distExtra[dc]);
                for (int k = 0; k < bestLen; ++k) insert(i + k);
                i += bestLen;
            } else { lit(d[i]); insert(i); ++i; }
        }
        lit(256);
        if (count > 0) out += (char)(bits & 0xFF);
        return out;
    }

    // Packs every file under folder into zipPath, inside a top folder named root/
    bool WriteZip(const std::string& folder, const std::string& root, const std::string& zipPath, std::string& error)
    {
        auto le16 = [](unsigned v) { std::string r(2, 0); r[0] = (char)v; r[1] = (char)(v >> 8); return r; };
        auto le32 = [](unsigned v) { std::string r(4, 0); for (int k = 0; k < 4; ++k) r[k] = (char)(v >> (8 * k)); return r; };
        std::time_t now = std::time(nullptr);
        std::tm tmv {};
#ifdef _WIN32
        localtime_s(&tmv, &now);
#else
        localtime_r(&now, &tmv);
#endif
        unsigned dosTime = (tmv.tm_hour << 11) | (tmv.tm_min << 5) | (tmv.tm_sec / 2);
        unsigned dosDate = ((tmv.tm_year - 80) << 9) | ((tmv.tm_mon + 1) << 5) | tmv.tm_mday;
        std::string zip, central;
        unsigned entries = 0;
        std::error_code ec;
        std::vector<fs::path> files;
        for (auto it = fs::recursive_directory_iterator(folder, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            if (ext == ".zip" || ext == ".AppImage") continue;        // earlier packages in the same folder
            files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        for (auto& f : files) {
            std::string data;
            if (!Files::ReadAll(f.string(), data)) { error = "can't read " + f.string(); return false; }
            std::string name = root + "/" + fs::relative(f, folder, ec).generic_string();
            std::string packed = Deflate(data);
            unsigned method = 8;
            if (packed.size() >= data.size()) { packed = data; method = 0; }
            if (zip.size() + packed.size() > 0xF0000000ull) { error = "the game is too big for a .zip (over 4 GB)"; return false; }
            unsigned crc = Crc32(data), offset = (unsigned)zip.size();
            bool exec = (fs::status(f, ec).permissions() & fs::perms::owner_exec) != fs::perms::none;
            std::string common = le16(20) + le16(0x0800) + le16(method) + le16(dosTime) + le16(dosDate) + le32(crc) +
                                 le32((unsigned)packed.size()) + le32((unsigned)data.size()) + le16((unsigned)name.size()) + le16(0);
            zip += le32(0x04034b50) + common + name + packed;
            central += le32(0x02014b50) + le16((3 << 8) | 20) + common + le16(0) + le16(0) + le16(0) +
                       le32((exec ? 0100755u : 0100644u) << 16) + le32(offset) + name;
            ++entries;
        }
        unsigned cdOffset = (unsigned)zip.size();
        zip += central + le32(0x06054b50) + le16(0) + le16(0) + le16(entries) + le16(entries) +
               le32((unsigned)central.size()) + le32(cdOffset) + le16(0);
        if (!Files::WriteAtomic(zipPath, zip)) { error = "can't write " + zipPath; return false; }
        return true;
    }

    // Is the open project's C++ exactly the template's - the built-in plugins and sample scripts that
    // build/linux/Prebuilt was compiled from? Plugins.sources lists them: "<fnv-1a 64 hex> <size> <path>" per file
    // (everything under Plugins/, and the .cpp/.h/.hpp files under Assets/). why: what differs.
    bool PrebuiltMatches(const std::string& prebuiltDir, std::string& why)
    {
        std::error_code ec;
        std::string list;
        if (!fs::exists(prebuiltDir + "/Plugins.so", ec) || !Files::ReadAll(prebuiltDir + "/Plugins.sources", list)) {
            why = "no ready-made Linux plugins in build/linux/Prebuilt";
            return false;
        }
        std::map<std::string, std::string> expected;          // path -> "hash size"
        std::istringstream in(list);
        std::string hash, size, path;
        while (in >> hash >> size && std::getline(in >> std::ws, path)) expected[path] = hash + " " + size;
        auto fnv = [](const std::string& d) {
            unsigned long long h = 1469598103934665603ull;
            for (unsigned char c : d) { h ^= c; h *= 1099511628211ull; }
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%016llx", h);
            return std::string(buf);
        };
        auto isCode = [](const fs::path& p) { std::string e = p.extension().string(); return e == ".cpp" || e == ".h" || e == ".hpp"; };
        size_t seen = 0;
        for (const char* top : { "Plugins", "Assets" })
            for (auto it = fs::recursive_directory_iterator(top, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec || !it->is_regular_file(ec)) continue;
                if (std::string(top) == "Assets" && !isCode(it->path())) continue;
                std::string rel = it->path().generic_string(), data;
                auto e = expected.find(rel);
                if (e == expected.end()) { why = rel + " is new"; return false; }
                Files::ReadAll(rel, data);
                if (e->second != fnv(data) + " " + std::to_string(data.size())) { why = rel + " was changed"; return false; }
                ++seen;
            }
        if (seen != expected.size()) { why = "some of the template's C++ files were removed"; return false; }
        return true;
    }

    // A name safe for .desktop / icon file names
    std::string DesktopId(const std::string& name)
    {
        std::string id;
        for (char c : name) id += (std::isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '-';
        return id.empty() ? "game" : id;
    }

    std::string Size(unsigned long long b)
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), b > 1048576 ? "%.1f MB" : "%.0f KB", b > 1048576 ? b / 1048576.0 : b / 1024.0);
        return buf;
    }
}

BuildWindow::~BuildWindow() { if (m_thread.joinable()) m_thread.join(); }

void BuildWindow::Log(const std::string& line)
{
    std::lock_guard<std::mutex> g(m_lock);
    m_log.push_back(line);
}

namespace {
    bool HostIsWindows() { return std::strcmp(Platform::Name(), "Windows") == 0; }

    // Everything a build needs to know about where it's going
    struct Target {
        bool windows = false;                // the game is a Windows game
        bool wsl = false;                    // a Linux game built on Windows (prebuilt pieces, or WSL)
        bool toolsInWsl = false;             // dlltool / strip run inside WSL (Windows computer)
        std::string prebuiltDir;             // Linux game from Windows: build/linux/Prebuilt (built-in plugins, ready-made)
        std::string os, exeName, libExt, buildDir, objDir;
        std::string playerExe, playerDef;    // the player to copy (+ Windows: its export list)
        std::string makePlayer;              // command that builds the player if it's missing
        std::string cxx, dlltool, strip;     // tools ("" = the normal ones)
        std::string wslExe;
        std::vector<std::pair<std::string, std::string>> libs;   // file -> its name next to the game
        std::vector<std::pair<std::string, std::string>> ffmpeg; // the bundled ffmpeg / ffprobe for this OS
        std::string ffmpegBuild;             // how to make them if they're missing
        std::string mksquashfs, runtime;     // AppImage tools (Linux games built on Linux)
        std::string problem;                 // why this target can't be built here
    };

    Target MakeTarget(int choice, const std::string& gameName)
    {
        Target t;
        bool host = HostIsWindows();
        t.windows = (choice == 0) ? host : !host;
        t.os = t.windows ? "Windows" : "Linux";
        t.exeName = gameName + (t.windows ? ".exe" : "");
        t.libExt = t.windows ? ".dll" : ".so";
        std::string engine = Project::EngineDirectory(), exeDir = Platform::ExecutableDirectory();
        std::error_code ec;
        std::string make = Platform::FindProgram(ProjectSettings::Get().EffectiveMakeCommand());
        unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
        {
            std::string ff = engine + "/ThirdParty/ffmpeg";
            std::string dir = ff + (t.windows ? "/bin/windows-x64/" : "/bin/linux-x64/"), e = t.windows ? ".exe" : "";
            t.ffmpeg = { { dir + "ffmpeg" + e, "ffmpeg" + e }, { dir + "ffprobe" + e, "ffprobe" + e } };
            t.ffmpegBuild = "git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git \"" + ff + "/src\" && sh \"" +
                            ff + "/build.sh\" " + (t.windows ? "windows" : "linux") + "   (needs nasm" + (t.windows ? " and mingw-w64)" : ")");
            if (!t.windows && !host) {
                t.mksquashfs = Platform::FindProgram("mksquashfs");
                t.runtime = engine + "/ThirdParty/appimage/runtime-x86_64";
            }
        }

        if (choice == 0 && !host) {                                      // Linux game on Linux
            t.buildDir = "tmp/GameBuild"; t.objDir = "tmp/GameObj";
            t.playerExe = Platform::ExecutablePath();
            t.strip = Platform::FindProgram("strip");
            if (fs::exists(fs::path(exeDir) / "libbrick_glslang.so", ec)) t.libs.push_back({ (fs::path(exeDir) / "libbrick_glslang.so").string(), "libbrick_glslang.so" });
            if (LuaApi::Load()) {
                std::string lua = Platform::LibraryPathOf((const void*)luaL_newstate);   // the loaded Lua function
                if (!lua.empty() && !fs::equivalent(lua, Platform::ExecutablePath(), ec)) t.libs.push_back({ lua, LuaApi::Source() });
            }
            std::string glfw = Platform::LibraryPathOf((const void*)&glfwInit);
            if (!glfw.empty() && !fs::equivalent(glfw, Platform::ExecutablePath(), ec)) t.libs.push_back({ glfw, "libglfw.so.3" });
        } else if (choice == 1 && !host) {                               // Windows game from Linux (MinGW)
            t.buildDir = "tmp/GameBuildWindows"; t.objDir = "tmp/GameObjWindows";
            t.cxx = Platform::FindProgram("x86_64-w64-mingw32-g++-posix");
            if (t.cxx.empty()) t.cxx = Platform::FindProgram("x86_64-w64-mingw32-g++");
            t.dlltool = Platform::FindProgram("x86_64-w64-mingw32-dlltool");
            t.strip = Platform::FindProgram("x86_64-w64-mingw32-strip");
            if (t.cxx.empty() || t.dlltool.empty())
                t.problem = "MinGW isn't installed - Debian/Ubuntu: sudo apt install mingw-w64   Arch: sudo pacman -S mingw-w64-gcc";
            std::string dir = engine + "/build/windows";
            t.playerExe = dir + "/BrickEditor.exe";
            t.playerDef = dir + "/BrickEditor.def";
            if (!make.empty())
                t.makePlayer = Platform::QuoteArg(make) + " -C " + Platform::QuoteArg(engine) + " TARGET=windows CONFIG=Release -j" + std::to_string(jobs);
            for (const char* d : { "brick_glslang.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll", "libssp-0.dll" })
                t.libs.push_back({ dir + "/" + d, d });                  // made next to the player by its build
        } else if (choice == 0 && host) {                                // Windows game on Windows
            t.buildDir = "tmp/GameBuild"; t.objDir = "tmp/GameObj";
            t.playerExe = Platform::ExecutablePath();
            t.playerDef = exeDir + "/BrickEditor.def";
            std::string tc = engine + "/ThirdParty/toolchain/windows-x64/bin";
            if (ProjectSettings::Get().makeCommand.empty() && fs::exists(tc + "/dlltool.exe", ec)) {   // the engine's own compiler
                t.dlltool = tc + "/dlltool.exe";
                t.strip = tc + "/strip.exe";
            } else {                                                     // your own MinGW (Make Command / PATH)
                t.dlltool = Platform::FindProgram("dlltool");
                t.strip = Platform::FindProgram("strip");
                if (t.dlltool.empty())
                    t.problem = "The engine's Windows compiler is missing (ThirdParty/toolchain/windows-x64 - it comes with the "
                                "Windows download, or make it with ThirdParty/toolchain/get_windows_toolchain.sh).";
            }
            for (auto& e : fs::directory_iterator(exeDir, ec))
                if (e.path().extension() == ".dll") t.libs.push_back({ e.path().string(), e.path().filename().string() });
        } else {                                                         // Linux game from Windows
            // The Windows download has a ready-made Linux player (build/linux) and the built-in plugins already
            // compiled for Linux (build/linux/Prebuilt): projects using only those (and Lua) need no Linux tools.
            // Only a project with its own C++ needs WSL to compile it for Linux.
            t.wsl = true;
            t.buildDir = "tmp/GameBuildLinux"; t.objDir = "tmp/GameObjLinux";
            t.prebuiltDir = engine + "/build/linux/Prebuilt";
            t.wslExe = !Platform::UnderWine() && Platform::WslInstalled() ? Platform::FindProgram("wsl") : "";
            if (!t.wslExe.empty()) { t.toolsInWsl = true; t.strip = "strip"; }
            t.playerExe = engine + "/build/linux/BrickEditor";
            if (!t.wslExe.empty())
                t.makePlayer = Platform::QuoteArg(t.wslExe) + " -e make -C " + Platform::QuoteArg(Platform::WslPath(engine)) + " TARGET=linux CONFIG=Release -j" + std::to_string(jobs);
            else if (!fs::exists(t.playerExe, ec))
                t.problem = "The Linux player isn't in build/linux - it comes with the Windows download of the engine.";
            t.libs.push_back({ engine + "/ThirdParty/glslang/bin/linux-x64/libbrick_glslang.so", "libbrick_glslang.so" });
            if (fs::exists(engine + "/build/linux/libglfw.so.3", ec))
                t.libs.push_back({ engine + "/build/linux/libglfw.so.3", "libglfw.so.3" });
        }
        return t;
    }
}

void BuildWindow::Start(EditorApp& app)
{
    if (m_running) return;
    if (m_thread.joinable()) m_thread.join();
    { std::lock_guard<std::mutex> g(m_lock); m_log.clear(); }
    m_done = m_ok = false;
    m_exe.clear();
    m_builtOther = (m_target == 1);
    if (app.sceneDirty) app.SaveScene();                 // the archive gets what's on disk

    // Looked up here: only the main thread may ask about loaded libraries
    std::string out = fs::absolute(m_out).lexically_normal().string();
    std::string name = GameFileName();
    Target t = MakeTarget(m_target, name);
    bool strip = m_strip;
    bool appImage = m_appImage && !t.windows && !t.wsl;
    bool zipIt = m_zip && (t.windows || !m_appImage || t.wsl);
    if (appImage && (t.mksquashfs.empty() || !fs::exists(t.runtime))) appImage = false;   // the window says why
    std::string validate;
    GameModule::MakeCommand("", validate);               // Project Settings checks (compiler, flags) apply to every target
    std::string engine = Project::EngineDirectory();

    m_running = true;
    m_step = 1;
    m_thread = std::thread([this, out, name, t, strip, appImage, zipIt, validate, engine]() {
        auto t0 = std::chrono::steady_clock::now();
        auto fail = [this](const std::string& why) { Log("FAILED: " + why); m_ok = false; m_done = true; m_running = false; };
        std::error_code ec;
        std::string err, output;
        if (!t.problem.empty()) return fail(t.problem);
        if (validate.rfind("Project Settings", 0) == 0) return fail(validate);    // a bad Compiler / Make Command / flag
        Log("Target: " + t.os + (t.windows != HostIsWindows() ? (HostIsWindows() ? " (from Windows)" : " (cross-compiled)") : ""));
        // a tool + file paths for its command line (inside WSL: Linux paths)
        auto T = [&](const std::string& tool) { return t.toolsInWsl ? Platform::QuoteArg(t.wslExe) + " -e " + tool : Platform::QuoteArg(tool); };
        auto P = [&](const std::string& path) {
            return Platform::QuoteArg(t.toolsInWsl ? Platform::WslPath(fs::absolute(path).string()) : path);
        };
        auto run = [&](const std::string& cmd, bool showAll) -> bool {
            Log("$ " + cmd);
            int code = Platform::RunCommand(cmd, output);
            size_t shown = 0;
            for (size_t p = 0; p < output.size() && shown < 40;) {
                size_t e = output.find('\n', p);
                std::string line = output.substr(p, e == std::string::npos ? std::string::npos : e - p);
                if (showAll || code != 0 || line.find("warning") != std::string::npos || line.find("error") != std::string::npos) { Log(line); ++shown; }
                if (e == std::string::npos) break;
                p = e + 1;
            }
            return code == 0;
        };

        // ---- 0. the player for this OS (first time: build it) ----
        if (!fs::exists(t.playerExe, ec)) {
            if (t.makePlayer.empty()) return fail("no player at " + t.playerExe + " and no make to build it");
            Log("First " + t.os + " build: making the " + t.os + " player (the engine in game mode) - this takes a few minutes...");
            bool made = run(t.makePlayer, false);
            if (made && !fs::exists(t.playerExe, ec)) {
                // make worked but made no player: the engine's Makefile doesn't know this target (an old Makefile)
                size_t from = output.size(), lines = 0;
                while (from > 0 && lines < 8) { --from; if (output[from] == '\n') ++lines; }
                if (from < output.size()) Log(output.substr(from));
                return fail("make finished but made no " + t.playerExe + " - the engine's Makefile is out of date. "
                            "In the engine folder run:  mv Makefile.new Makefile   (if Makefile.new is there), then build again.");
            }
            if (!made) return fail("building the " + t.os + " player failed (see above)");
        }

        // ---- 1. game code, Release ----
        std::string vars = std::string("TARGET=") + (t.windows ? "windows" : "linux") + " CONFIG=Release BUILD=" + t.buildDir + " OBJ=" + t.objDir;
        if (t.windows) {
            // the game's DLLs import the engine from the game's own .exe name, not "BrickEditor.exe"
            fs::create_directories(t.buildDir, ec);
            // The linker's export list has a few compiler-made names with '.' in them (thread-local helpers)
            // that dlltool can't read - game code never uses those, so they're left out.
            std::string def;
            if (!Files::ReadAll(t.playerDef, def)) return fail("no export list next to the player (" + t.playerDef + ") - rebuild it with make TARGET=windows");
            std::istringstream in(def);
            std::string clean, line;
            while (std::getline(in, line)) {
                size_t b = line.find_first_not_of(" \t");
                std::string sym = b == std::string::npos ? "" : line.substr(b, line.find_first_of(" \t", b) - b);
                if (sym.find('.') == std::string::npos) clean += line + "\n";
            }
            std::string gameDef = t.buildDir + "/Game.def", implib = t.buildDir + "/libGame.a";
            if (!Files::WriteAtomic(gameDef, clean)) return fail("can't write " + gameDef);
            if (!run(T(t.dlltool) + " --input-def " + P(gameDef) + " --dllname " +
                     Platform::QuoteArg(t.exeName) + " --output-lib " + P(implib), false))
                return fail("couldn't make the import library for " + t.exeName);
            vars += " ENGINE_IMPLIB=" + implib;
        }
        // Linux game from Windows: the ready-made built-in plugins when the project's code is just those
        bool usePrebuilt = false;
        if (!t.prebuiltDir.empty()) {
            std::string why;
            usePrebuilt = PrebuiltMatches(t.prebuiltDir, why);
            if (!usePrebuilt) {
                if (t.wslExe.empty())
                    return fail("this project has its own C++ code (" + why + "), so building it for Linux from Windows needs WSL "
                                "to compile it: in PowerShell (as administrator) run  wsl --install , restart, then in Ubuntu run  "
                                "sudo apt install make g++ libglfw3-dev . Projects using only the built-in components and Lua "
                                "don't need it.");
                Log("Compiling the project's own C++ for Linux through WSL (" + why + ")");
            }
        }
        std::string cmd;
        if (usePrebuilt) {
            fs::create_directories(t.buildDir, ec);
            fs::remove(t.buildDir + "/GameScripts.so", ec);
            for (const char* lib : { "Plugins.so", "GameScripts.so" })
                if (fs::exists(t.prebuiltDir + "/" + lib, ec) && !Files::Copy(t.prebuiltDir + "/" + lib, t.buildDir + "/" + lib, err))
                    return fail(err);
            Log("Game code: the template's plugins and scripts, ready-made for Linux (no compiling needed)");
        } else if (!t.prebuiltDir.empty()) {
            std::string we = Platform::WslPath(engine);
            const ProjectSettings& s = ProjectSettings::Get();
            cmd = Platform::QuoteArg(t.wslExe) + " -e make -f " + Platform::QuoteArg(we + "/Tools/Project.mk") + " " +
                  Platform::QuoteArg("ENGINE_DIR=" + we) + " CXX=g++ " + vars;
            if (!s.extraFlags.empty()) cmd += " " + Platform::QuoteArg("EXTRA_FLAGS=" + s.extraFlags);
        } else {
            cmd = GameModule::MakeCommand(vars, err, t.cxx);
            if (cmd.empty()) return fail(err);
        }
        if (!usePrebuilt) {
            if (!run(cmd, false)) return fail("the game code didn't compile (see above)");
            Log("Game code compiled.");
        }

        // ---- 2. archive ----
        m_step = 2;
        unsigned long long dataBytes = 0;
        auto files = CollectFiles(dataBytes);
        std::string plugins = t.buildDir + "/Plugins" + t.libExt, scripts = t.buildDir + "/GameScripts" + t.libExt;
        if (!fs::exists(plugins, ec)) return fail("no " + plugins + " after compiling");
        files.push_back({ "Code/Plugins" + t.libExt, plugins });
        if (fs::exists(scripts, ec)) files.push_back({ "Code/GameScripts" + t.libExt, scripts });
        bool ffmpegNeeded = NeedsFfmpeg(files);
        fs::create_directories(out, ec);
        if (ec) return fail("can't create " + out + ": " + ec.message());
        // An AppImage is made from a folder (AppDir) with the game in usr/bin; otherwise the game goes straight to the output folder
        std::string appDir = fs::absolute("tmp/AppDir").string();
        std::string stage = out;
        if (appImage) {
            fs::remove_all(appDir, ec);
            stage = appDir + "/usr/bin";
            fs::create_directories(stage, ec);
            if (ec) return fail("can't create " + stage + ": " + ec.message());
        }
        std::string pak = (fs::path(stage) / (name + ".brickpak")).string();
        if (!Files::WriteArchive(pak, files, err)) return fail(err);
        Log("Packed " + std::to_string(files.size()) + " files (" + Size(dataBytes) + " of assets, plus the game code) into " +
            fs::path(pak).filename().string() + " (" + Size(fs::file_size(pak, ec)) + ")");

        // ---- 3. player + libraries ----
        m_step = 3;
        std::string exe = (fs::path(stage) / t.exeName).string();
        if (!CopyFile(t.playerExe, exe, err)) return fail(err);
        fs::permissions(exe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
        std::string o;
        if (strip && !t.strip.empty() && Platform::RunCommand(T(t.strip) + " --strip-debug " + P(exe), o) == 0)
            Log("Player: " + t.exeName + " (" + Size(fs::file_size(exe, ec)) + ", debug info removed)");
        else Log("Player: " + t.exeName + " (" + Size(fs::file_size(exe, ec)) + ")");
        for (auto& l : t.libs) {
            if (!fs::exists(l.first, ec)) { Log("warning: " + l.first + " not found"); continue; }
            std::string to = (fs::path(stage) / l.second).string();
            if (!CopyFile(l.first, to, err)) { Log("warning: " + err); continue; }
            if (strip && t.windows && !t.strip.empty() &&            // MinGW's runtime DLLs ship with debug info (libstdc++: 26 MB -> 2 MB)
                Platform::RunCommand(T(t.strip) + " --strip-debug " + P(to), o) == 0)
                Log("Library: " + l.second + " (" + Size(fs::file_size(to, ec)) + ")");
            else Log("Library: " + l.second);
        }
        // ffmpeg / ffprobe: only for games with videos or non-WAV sounds (the engine reads WAV and GIF itself)
        bool ffmpegBundled = false;
        if (ffmpegNeeded) {
            bool have = true;
            for (auto& f : t.ffmpeg) have = have && fs::exists(f.first, ec);
            if (have) {
                for (auto& f : t.ffmpeg) {
                    std::string to = (fs::path(stage) / f.second).string();
                    if (!CopyFile(f.first, to, err)) { Log("warning: " + err); continue; }
                    fs::permissions(to, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
                    Log("Bundled: " + f.second + " (" + Size(fs::file_size(to, ec)) + ")");
                }
                CopyFile(engine + "/ThirdParty/ffmpeg/LICENSE.txt", (fs::path(stage) / "FFMPEG_LICENSE.txt").string(), err);
                CopyFile(engine + "/ThirdParty/ffmpeg/build.sh", (fs::path(stage) / "FFMPEG_BUILD.txt").string(), err);  // how it was built
                ffmpegBundled = true;
            } else {
                Log("warning: the game has videos / non-WAV sounds, but the engine's " + t.os + " ffmpeg hasn't been built, so it isn't "
                    "bundled - players would need ffmpeg installed. Build it once (a few minutes), then build the game again:");
                Log("    " + t.ffmpegBuild);
            }
        }
        bool glfwShipped = false;
        for (auto& l : t.libs) glfwShipped = glfwShipped || l.second == "libglfw.so.3";
        if (!t.prebuiltDir.empty() && !glfwShipped && !t.wslExe.empty()) {   // GLFW from inside WSL, next to the game
            std::string to = Platform::WslPath((fs::path(stage) / "libglfw.so.3").string());
            if (run(Platform::QuoteArg(t.wslExe) + " -e sh -c " + Platform::QuoteArg("cp -L \"$(ldconfig -p | awk '/libglfw.so.3 /{print $NF; exit}')\" \"$0\"") +
                    " " + Platform::QuoteArg(to), false)) Log("Library: libglfw.so.3");
            else Log("warning: couldn't copy GLFW from WSL - players need libglfw3 installed");
        }
        // ---- LICENSES.txt: the credits this game must carry (engine MIT + the libraries inside it) ----
        {
            auto file = [&](const std::string& rel) { std::string text; Files::ReadAll(engine + "/" + rel, text); return text; };
            std::string bar(78, '=');
            std::string lic =
                name + " - licenses of the software inside this game\n\n"
                "This game was made with Brick Engine. The game itself belongs to its creator; the texts below are the\n"
                "licenses of the engine and of the libraries built into this game, which ask to be included with it.\n";
            auto section = [&](const std::string& title, const std::string& note, const std::string& text) {
                lic += "\n" + bar + "\n" + title + "\n" + (note.empty() ? "" : note + "\n") + bar + "\n\n" + text + (text.empty() || text.back() == '\n' ? "" : "\n");
            };
            section("Brick Engine", "", file("LICENSE"));
            section("Dear ImGui", "https://github.com/ocornut/imgui", file("ThirdParty/imgui/LICENSE.txt"));
            section("ImGuizmo", "https://github.com/CedricGuillemet/ImGuizmo", file("ThirdParty/ImGuizmo/LICENSE"));
            section("GLM (used under the MIT License)", "https://github.com/g-truc/glm", file("ThirdParty/glm/copying.txt"));
            section("JSON for Modern C++ (nlohmann/json)", "https://github.com/nlohmann/json", file("ThirdParty/nlohmann/LICENSE.MIT"));
            section("Lua 5.4", "https://www.lua.org", file("ThirdParty/lua/LICENSE.txt"));
            section("glslang", "https://github.com/KhronosGroup/glslang (built without Bison files, optimizer or HLSL - the GPL text below doesn't apply)",
                    file("ThirdParty/glslang/LICENSE.txt"));
            section("Vulkan-Headers and Vulkan video headers", "https://github.com/KhronosGroup/Vulkan-Headers", file("ThirdParty/vulkan/LICENSE.txt"));
            section("GLFW", "https://www.glfw.org", file("ThirdParty/glfw/LICENSE.md"));
            if (t.windows)
                section("mingw-w64 runtime (start-up code, winpthreads)", "https://www.mingw-w64.org", file("ThirdParty/mingw-runtime/COPYING.mingw-w64.txt"));
            if (appImage)
                section("AppImage type2-runtime", "https://github.com/AppImage/type2-runtime", file("ThirdParty/appimage/LICENSE"));
            if (ffmpegBundled)
                section("FFmpeg", "",
                    "This software uses code of FFmpeg (https://ffmpeg.org) licensed under the LGPLv2.1.\n"
                    "ffmpeg / ffprobe are separate programs that the game runs to decode videos and sounds; they are\n"
                    "not linked into the game. They are the unmodified FFmpeg 7.1.1 source (git tag n7.1.1,\n"
                    "https://github.com/FFmpeg/FFmpeg), built as shown in FFMPEG_BUILD.txt.\n"
                    "Its license is in FFMPEG_LICENSE.txt.\n");
            Files::WriteAtomic((fs::path(stage) / "LICENSES.txt").string(), lic);
            if (stage != out) Files::WriteAtomic((fs::path(out) / "LICENSES.txt").string(), lic);   // next to the AppImage too
            Log("Credits: LICENSES.txt (engine + libraries inside the game)");
        }

        std::string runName = appImage ? name + "-x86_64.AppImage" : t.exeName;
        std::string readme =
            name + "\n\nRun " + runName + (appImage ? " (make it executable first if needed: chmod +x).\n" : " (keep the files of this folder together).\n") +
            "The game's files are inside " + name + ".brickpak - it's read straight into memory while the game runs.\n" +
            (t.windows ? "Saves and logs go to %APPDATA%\\BrickEngine\\Saves\\" + name + ".\n"
                       : "Saves and logs go to ~/.config/BrickEngine/Saves/" + name + ".\n") +
            "F3 in the game shows how much of it is in memory.\n"
            "LICENSES.txt: the licenses of the engine and libraries inside this game.\n" +
            (t.windows ? "Needs Windows 10 or newer with an OpenGL 3.3 / Vulkan graphics driver.\n"
                       : "Needs a Vulkan or OpenGL driver.\n");
        Files::WriteAtomic((fs::path(out) / "README.txt").string(), readme);

        // ---- 4. AppImage: runtime + squashfs of the AppDir, in one file ----
        if (appImage) {
            std::string id = DesktopId(name);
            Files::WriteAtomic(appDir + "/AppRun",
                "#!/bin/sh\n# Starts the game inside this AppImage\nHERE=\"$(dirname \"$(readlink -f \"$0\")\")\"\n"
                "exec \"$HERE/usr/bin/" + t.exeName + "\" \"$@\"\n");
            fs::permissions(appDir + "/AppRun", fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                            fs::perms::others_read | fs::perms::others_exec, fs::perm_options::replace, ec);
            Files::WriteAtomic(appDir + "/" + id + ".desktop",
                "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=AppRun\nIcon=" + id + "\nCategories=Game;\nTerminal=false\n");
            Files::WriteAtomic(appDir + "/" + id + ".png", MakePng(WindowIcon::k64, 64, 64));
            fs::create_symlink(id + ".png", appDir + "/.DirIcon", ec);
            // Everyone must be able to read the image (it's mounted as root-owned): the editor itself creates
            // files private to you, so set normal permissions on the AppDir first
            using P = fs::perms;
            const P dirPerm = P::owner_all | P::group_read | P::group_exec | P::others_read | P::others_exec;
            fs::permissions(appDir, dirPerm, fs::perm_options::replace, ec);
            for (auto it = fs::recursive_directory_iterator(appDir, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (it->is_symlink(ec)) continue;
                if (it->is_directory(ec)) { fs::permissions(it->path(), dirPerm, fs::perm_options::replace, ec); continue; }
                bool exec = (it->status(ec).permissions() & P::owner_exec) != P::none;
                fs::permissions(it->path(), exec ? dirPerm : (P::owner_read | P::owner_write | P::group_read | P::others_read),
                                fs::perm_options::replace, ec);
            }
            std::string squash = fs::absolute("tmp/AppImage.squashfs").string();
            fs::remove(squash, ec);
            if (!run(Platform::QuoteArg(t.mksquashfs) + " " + Platform::QuoteArg(appDir) + " " + Platform::QuoteArg(squash) +
                     " -root-owned -noappend -comp zstd -quiet -no-progress", false))
                return fail("mksquashfs couldn't pack the game (see above)");
            std::string img = (fs::path(out) / runName).string();
            std::string runtime, body;
            if (!Files::ReadAll(t.runtime, runtime) || !Files::ReadAll(squash, body)) return fail("couldn't read the AppImage runtime / image");
            if (!Files::WriteAtomic(img, runtime + body)) return fail("couldn't write " + img);
            fs::permissions(img, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
            fs::remove(squash, ec);
            // the loose files of an earlier folder build would only confuse players: the AppImage has them all
            for (const std::string& f : { t.exeName, name + ".brickpak", std::string("libbrick_glslang.so"), std::string("libglfw.so.3"),
                                          std::string("liblua5.4.so.0"), std::string("ffmpeg"), std::string("ffprobe"), std::string("FFMPEG_LICENSE.txt") })
                fs::remove(fs::path(out) / f, ec);
            Log("AppImage: " + runName + " (" + Size(fs::file_size(img, ec)) + ") - one file, runs on most Linux systems");
            exe = img;
        }

        // ---- one .zip of the whole folder, to send to people ----
        if (zipIt && !appImage) {
            std::string zipPath = (fs::path(out) / (name + "-" + t.os + ".zip")).string();
            fs::remove(zipPath, ec);
            Log("Packing " + fs::path(zipPath).filename().string() + "...");
            if (!WriteZip(out, name, zipPath, err)) return fail(err);
            Log("Zip: " + fs::path(zipPath).filename().string() + " (" + Size(fs::file_size(zipPath, ec)) + ") - send this one file; "
                "players unzip it and run " + t.exeName);
        }

        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        char done[128];
        std::snprintf(done, sizeof(done), "Built in %.1f s.", secs);
        Log(done);
        m_exe = exe;
        m_step = 4;
        m_ok = true;
        m_done = true;
        m_running = false;
    });
}

void BuildWindow::Draw(EditorApp& app, bool* open)
{
    if (!m_out[0]) {
        std::string def = Project::Directory() + "/Builds/" + Platform::Name();   // this OS first
        std::snprintf(m_out, sizeof(m_out), "%s", def.c_str());
    }
    ImGui::SetNextWindowSize(ImVec2(720, 520), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Build", open)) { ImGui::End(); return; }

    const ProjectSettings& s = ProjectSettings::Get();
    ImGui::SeparatorText("Game");
    ImGui::Text("Name: %s", GameFileName().c_str());
    ImGui::SameLine(); ImGui::TextDisabled("(Project Settings > General > Product Name)");
    ImGui::Text("Starts with: %s", s.startScene.c_str());
    if (!Files::Exists(s.startScene)) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "- not found!"); }
    ImGui::Text("Renderer: %s", s.graphicsApi == GraphicsAPI::Vulkan ? "Vulkan (falls back to OpenGL if unavailable)" : "OpenGL");

    ImGui::SeparatorText("Target");
    bool host = HostIsWindows();
    int before = m_target;
    ImGui::RadioButton(host ? "Windows (this PC)" : "Linux (this PC)", &m_target, 0);
    ImGui::SameLine();
    ImGui::RadioButton(host ? "Linux" : "Windows (cross-compile with MinGW)", &m_target, 1);
    if (m_target != before) {                       // the default folder follows the target
        std::string oldDef = Project::Directory() + "/Builds/" + ((before == 0) == host ? "Windows" : "Linux");
        if (oldDef == m_out) {
            std::string def = Project::Directory() + "/Builds/" + ((m_target == 0) == host ? "Windows" : "Linux");
            std::snprintf(m_out, sizeof(m_out), "%s", def.c_str());
        }
    }
    if (m_target == 1) {
        Target t = MakeTarget(1, GameFileName());
        std::error_code ec;
        ImGui::PushTextWrapPos(0.0f);
        if (!t.problem.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", t.problem.c_str());
        else if (!fs::exists(t.playerExe, ec)) ImGui::TextDisabled("The first %s build also builds the %s player (a few minutes).", t.os.c_str(), t.os.c_str());
        else if (t.wsl)
            ImGui::TextDisabled("Uses the ready-made Linux player and built-in plugins - nothing to install. Only a project with its "
                                "own C++ code needs WSL to compile that for Linux (%s).", t.wslExe.empty() ? "not installed" : "installed");
        else ImGui::TextDisabled("%s player: %s", t.os.c_str(), t.playerExe.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::InputText("Output folder", m_out, sizeof(m_out));
    ImGui::Checkbox("Remove debug info from the player (smaller)", &m_strip);
    {
        Target cur = MakeTarget(m_target, GameFileName());
        if (!cur.windows) {
            if (cur.wsl) ImGui::TextDisabled("AppImage packaging is only available when building on Linux.");
            else {
                ImGui::Checkbox("Pack as one AppImage file (runs on most Linux systems)", &m_appImage);
                std::error_code ec;
                if (m_appImage && cur.mksquashfs.empty())
                    ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Needs mksquashfs: sudo apt install squashfs-tools (Arch: sudo pacman -S squashfs-tools) - until then it's a folder.");
                else if (m_appImage && !fs::exists(cur.runtime, ec))
                    ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "The AppImage runtime is missing: %s", cur.runtime.c_str());
            }
        }
        if (cur.windows || cur.wsl || !m_appImage)
            ImGui::Checkbox("Also pack it into one .zip (to send to people)", &m_zip);
        std::error_code ec;
        ImGui::PushTextWrapPos(0.0f);
        if (!fs::exists(cur.ffmpeg[0].first, ec))
            ImGui::TextDisabled("Videos / non-WAV sounds: the engine's %s ffmpeg isn't built yet (see README) - games with them would need ffmpeg installed.", cur.os.c_str());
        ImGui::PopTextWrapPos();
    }

    std::vector<std::string> outdated = OutdatedPlugins();
    if (!outdated.empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("These Plugins files come from an older engine version and read files only from the disk, "
                           "so a built game couldn't load materials / Lua scripts from its archive:");
        ImGui::PopStyleColor();
        for (auto& f : outdated) ImGui::BulletText("%s", f.c_str());
        if (ImGui::Button("Update them from the engine template (old ones kept as .bak)")) {
            for (auto& f : outdated) {
                std::string err;
                fs::path templ = fs::path(Project::TemplateDirectory()) / f;
                if (!Files::Copy(f, f + ".bak", err) || !Files::Copy(templ.string(), f, err))
                    BE::Log::Error("Couldn't update %s: %s", f.c_str(), err.c_str());
            }
            app.Recompile();
        }
    }

    ImGui::Spacing();
    ImGui::BeginDisabled(m_running);
    if (ImGui::Button(m_running ? "Building..." : "Build", ImVec2(160, 0))) Start(app);
    ImGui::EndDisabled();
    if (m_done && m_ok) {
        ImGui::SameLine();
        if (!m_builtOther) {                 // a game for the other OS is tested there
            if (ImGui::Button("Run the game", ImVec2(140, 0))) Platform::LaunchProcess(m_exe, {});
            ImGui::SameLine();
        }
        if (ImGui::Button("Open folder")) Platform::OpenExternally(m_out);
    }
    if (m_running) { ImGui::SameLine(); ImGui::TextDisabled("%d/3  %s", (int)m_step, kSteps[m_step]); }
    else if (m_done) { ImGui::SameLine(); ImGui::TextColored(m_ok ? ImVec4(0.5f, 0.9f, 0.5f, 1) : ImVec4(1, 0.5f, 0.4f, 1), m_ok ? "Build succeeded" : "Build failed"); }

    ImGui::Spacing();
    ImGui::BeginChild("##buildlog", ImVec2(0, 0), ImGuiChildFlags_Borders);
    {
        std::lock_guard<std::mutex> g(m_lock);
        for (auto& l : m_log) {
            bool bad = l.rfind("FAILED", 0) == 0 || l.find("error") != std::string::npos;
            if (bad) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", l.c_str());
            else ImGui::TextWrapped("%s", l.c_str());
        }
        if (m_running && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace BE
