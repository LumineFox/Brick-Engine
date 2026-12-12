// =============================================================================
//  LinuxCrash.cpp  -  What happens when the engine crashes on Linux.
//
//  On SIGSEGV / SIGABRT / SIGFPE / SIGILL / SIGBUS we write, next to the log:
//    Log/Editor_<date>_<time>_crash.txt   signal, fault address, registers,
//                                         backtrace, loaded libraries
//    Log/Editor_<date>_<time>_crash.core  full memory dump (needs gdb installed)
//
//  Open the dump with:   gdb <engine>/BrickEditor Log/<name>_crash.core
//  then type "bt" to see where it crashed.
//
//  Code in a signal handler must be very careful (no malloc, no locks), so
//  every path and string is prepared in advance when the handler is installed.
// =============================================================================
#if defined(__linux__)
#include "Platform/Platform.h"
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ucontext.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <sys/resource.h>

namespace BE {
namespace Platform {

namespace {
    char g_txtPath[1024];
    char g_corePath[1024];
    char g_logPath[1024];
    char g_gdbPath[512];
    char g_gdbCommand[1200];      // "generate-core-file <path>"
    char g_pidText[32];
    bool g_haveGdb = false;
    volatile sig_atomic_t g_inHandler = 0;
    std::string g_altStack;

    void Write(int fd, const char* s)  { if (s) { ssize_t r = write(fd, s, strlen(s)); (void)r; } }

    void WriteHex(int fd, unsigned long v)
    {
        char buf[19] = "0x0000000000000000";
        for (int i = 17; i >= 2; --i) { int d = (int)(v & 0xF); buf[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v >>= 4; }
        Write(fd, buf);
    }

    void WriteDec(int fd, long v)
    {
        char buf[24]; int i = 22; buf[23] = '\0';
        bool neg = v < 0; if (neg) v = -v;
        do { buf[i--] = (char)('0' + v % 10); v /= 10; } while (v && i > 0);
        if (neg) buf[i--] = '-';
        Write(fd, buf + i + 1);
    }

    const char* SignalName(int sig)
    {
        switch (sig) {
            case SIGSEGV: return "SIGSEGV (bad memory access - null/dangling pointer, out of bounds)";
            case SIGABRT: return "SIGABRT (abort - failed assert or uncaught C++ exception)";
            case SIGFPE:  return "SIGFPE (math error - e.g. integer divide by zero)";
            case SIGILL:  return "SIGILL (illegal instruction)";
            case SIGBUS:  return "SIGBUS (bad memory alignment / mapped file gone)";
            default:      return "unknown signal";
        }
    }

    void CopyFile(int outFd, const char* path)
    {
        int in = open(path, O_RDONLY);
        if (in < 0) return;
        char buf[4096];
        ssize_t n;
        while ((n = read(in, buf, sizeof(buf))) > 0) { ssize_t r = write(outFd, buf, (size_t)n); (void)r; }
        close(in);
    }

    void DumpCore()
    {
        if (!g_haveGdb) return;
        pid_t child = fork();
        if (child == 0) {
            int devnull = open("/dev/null", O_WRONLY);
            if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
            umask(077);   // the memory dump holds everything the editor had in memory: only you can read it
            const char* argv[] = { "gdb", "-p", g_pidText, "-batch", "-ex", g_gdbCommand, nullptr };
            execv(g_gdbPath, (char* const*)argv);
            _exit(127);
        }
        if (child > 0) { int status; waitpid(child, &status, 0); }
    }

    void Handler(int sig, siginfo_t* info, void* context)
    {
        if (g_inHandler) _exit(128 + sig);   // crashed while handling a crash
        g_inHandler = 1;

        int fd = open(g_txtPath, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);   // only you can read it
        if (fd >= 0) {
            Write(fd, "==== Brick Engine crash report ====\n");
            Write(fd, "Signal:        "); Write(fd, SignalName(sig)); Write(fd, "\n");
            Write(fd, "Fault address: "); WriteHex(fd, (unsigned long)(info ? info->si_addr : nullptr)); Write(fd, "\n");
            Write(fd, "Time (unix):   "); WriteDec(fd, (long)time(nullptr)); Write(fd, "\n");
            Write(fd, "Session log:   "); Write(fd, g_logPath); Write(fd, "\n");
#if defined(__x86_64__)
            if (context) {
                ucontext_t* uc = (ucontext_t*)context;
                Write(fd, "\nRegisters:\n  RIP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RIP]);
                Write(fd, "  RSP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RSP]);
                Write(fd, "  RBP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RBP]);
                Write(fd, "\n");
            }
#else
            (void)context;
#endif
            Write(fd, "\nBacktrace (most recent call first):\n");
            void* frames[64];
            int n = backtrace(frames, 64);
            backtrace_symbols_fd(frames, n, fd);
            Write(fd, "\nTip: names like GameScripts_*.so or Plugins_*.so point at your project code.\n");
            if (g_haveGdb) { Write(fd, "Memory dump:   "); Write(fd, g_corePath); Write(fd, "\n  open it with: gdb BrickEditor <dump>   then type: bt\n  (your crash is the line just below \"<signal handler called>\")\n"); }
            else Write(fd, "Memory dump:   not written - install gdb to get full .core dumps\n");
            Write(fd, "\nLoaded libraries / memory map:\n");
            CopyFile(fd, "/proc/self/maps");
            close(fd);
        }
        DumpCore();
        raise(sig);   // SA_RESETHAND restored the default action: let the OS finish the crash
    }

    bool FindInPath(const char* exe, char* out, size_t outSize)
    {
        const char* path = std::getenv("PATH");
        if (!path) return false;
        std::string p(path);
        size_t start = 0;
        while (start <= p.size()) {
            size_t end = p.find(':', start);
            std::string dir = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
            // only absolute folders: "" or "." would mean the current folder (the project), where
            // anyone could leave a fake "gdb" to be run when the editor crashes
            if (!dir.empty() && dir[0] == '/') {
                std::string full = dir + "/" + exe;
                if (access(full.c_str(), X_OK) == 0 && full.size() < outSize) { memcpy(out, full.c_str(), full.size() + 1); return true; }
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return false;
    }
}

void InstallCrashHandler(const std::string& stem, const std::string& logPath)
{
    snprintf(g_txtPath, sizeof(g_txtPath), "%s_crash.txt", stem.c_str());
    snprintf(g_corePath, sizeof(g_corePath), "%s_crash.core", stem.c_str());
    snprintf(g_logPath, sizeof(g_logPath), "%s", logPath.c_str());
    snprintf(g_pidText, sizeof(g_pidText), "%d", (int)getpid());
    snprintf(g_gdbCommand, sizeof(g_gdbCommand), "generate-core-file %s", g_corePath);
    g_haveGdb = FindInPath("gdb", g_gdbPath, sizeof(g_gdbPath));

    // Allow our own gdb child to attach (Yama ptrace_scope=1 blocks it otherwise)
#if defined(PR_SET_PTRACER)
    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
#endif
    prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);
    if (!g_haveGdb) {
        // No gdb: at least let the OS keep a core (see `coredumpctl list`)
        struct rlimit rl = { RLIM_INFINITY, RLIM_INFINITY };
        setrlimit(RLIMIT_CORE, &rl);
    }

    // Warm up backtrace() now (it loads libgcc lazily, which isn't safe in a handler)
    void* warm[2];
    backtrace(warm, 2);

    // Separate stack so even a stack overflow can be reported
    g_altStack.resize(64 * 1024);
    stack_t ss {};
    ss.ss_sp = &g_altStack[0];
    ss.ss_size = g_altStack.size();
    sigaltstack(&ss, nullptr);

    struct sigaction sa {};
    sa.sa_sigaction = Handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for (int sig : { SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS })
        sigaction(sig, &sa, nullptr);
}

} // namespace Platform
} // namespace BE
#endif
