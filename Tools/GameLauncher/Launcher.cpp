// =============================================================================
//  Launcher.cpp  -  the small program players start for an encrypted game (Build window >
//  Encrypt the game files > Launcher). It has no window of its own: it starts the real game
//  (<Game>_Data/<Game>) with the game's key on the command line (--key <hex>), passes on any
//  arguments it was given (e.g. --renderer=vulkan), and on Windows hides the game's console.
//
//  Today it doesn't check anything else. Later it's the place to check that the player owns the
//  game before starting it.
//
//  `make` builds it once (build/BrickLauncher, build/windows/BrickLauncher.exe). For each game
//  the Build window copies it and writes the game's details into kSlot below - so making a game
//  needs no compiler for the launcher, on any OS. It uses nothing but the OS (no engine code,
//  no DLLs next to it: it's linked statically).
// =============================================================================
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <climits>
  #include <unistd.h>
#endif

// Filled in by the Build window in each game's copy:
//   marker (32 bytes, how the Build window finds the slot) | mask (32) | key XOR mask (32) | game path (160, '/', ends with 0)
// The key is only masked, not hidden: this stops casual reading of the file, nothing more.
static volatile const unsigned char kSlot[32 + 32 + 32 + 160] = "BRICK-LAUNCHER-SLOT-v1-5c0e9a7d";

static std::string KeyHex()
{
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    for (int i = 0; i < 32; ++i) {
        unsigned char k = (unsigned char)(kSlot[64 + i] ^ kSlot[32 + i]);
        hex += digits[k >> 4];
        hex += digits[k & 15];
    }
    return hex;
}

static std::string GamePath()
{
    std::string path;
    for (int i = 0; i < 159 && kSlot[96 + i]; ++i) path += (char)kSlot[96 + i];
    return path;
}

#if defined(_WIN32)
static std::wstring Wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static void Message(const std::wstring& text)
{
    MessageBoxW(nullptr, text.c_str(), L"Game launcher", MB_OK | MB_ICONERROR);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    std::string rel = GamePath();
    if (rel.empty()) { Message(L"This launcher hasn't been set up for a game."); return 1; }

    wchar_t self[32768];
    DWORD n = GetModuleFileNameW(nullptr, self, 32768);
    std::wstring dir(self, n);
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    std::wstring game = dir + Wide(rel);
    for (wchar_t& c : game) if (c == L'/') c = L'\\';
    std::wstring gameDir = game.substr(0, game.find_last_of(L'\\'));

    // our own arguments, without our program name (it may be quoted)
    const wchar_t* rest = GetCommandLineW();
    if (*rest == L'"') { ++rest; while (*rest && *rest != L'"') ++rest; if (*rest) ++rest; }
    else while (*rest && *rest != L' ' && *rest != L'\t') ++rest;
    while (*rest == L' ' || *rest == L'\t') ++rest;

    std::wstring cmd = L"\"" + game + L"\" --key " + Wide(KeyHex());
    if (*rest) cmd += L" " + std::wstring(rest);

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi {};
    // CREATE_NO_WINDOW: the game is a console program; this keeps its console window from showing
    if (!CreateProcessW(game.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, gameDir.c_str(), &si, &pi)) {
        Message(L"Couldn't start the game:\n" + game);
        return 1;
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);      // stays until the game ends (so stores and tools see it running)
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (code != 0) {
        std::wstring name = game.substr(game.find_last_of(L'\\') + 1);
        if (name.size() > 4) name.resize(name.size() - 4);   // ".exe"
        Message(L"The game stopped with an error (code " + std::to_wstring(code) + L").\n\nIts log is in %APPDATA%\\BrickEngine\\Saves\\" + name + L".");
    }
    return (int)code;
}
#else
int main(int argc, char** argv)
{
    std::string rel = GamePath();
    if (rel.empty()) { std::fprintf(stderr, "This launcher hasn't been set up for a game.\n"); return 1; }
    char self[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (n <= 0) { std::fprintf(stderr, "Can't find where the launcher is.\n"); return 1; }
    std::string dir(self, (size_t)n);
    dir = dir.substr(0, dir.rfind('/') + 1);
    std::string game = dir + rel, key = KeyHex();

    std::vector<char*> args;
    args.push_back(&game[0]);
    static char keyArg[] = "--key";
    args.push_back(keyArg);
    args.push_back(&key[0]);
    for (int i = 1; i < argc; ++i) args.push_back(argv[i]);   // e.g. --renderer=vulkan
    args.push_back(nullptr);
    execv(game.c_str(), args.data());                          // the game takes over this process
    std::perror(("Can't start the game: " + game).c_str());
    return 127;
}
#endif
