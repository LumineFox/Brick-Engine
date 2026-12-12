// WindowsFolderPicker.cpp - Platform::PickFolder on Windows: Explorer's "Select Folder" window (IFileOpenDialog).
#include "Platform/Platform.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include <string>

namespace BE {
namespace Platform {

static std::wstring WidenPath(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    for (wchar_t& c : w) if (c == L'/') c = L'\\';
    return w;
}

static std::string NarrowPath(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

PickResult PickFolder(const std::string& title, const std::string& startFolder, std::string& picked)
{
    // (runs on a worker thread: COM is set up for this thread only)
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    PickResult result = PickResult::Unavailable;
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&dialog))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        dialog->SetTitle(WidenPath(title).c_str());
        if (!startFolder.empty()) {
            IShellItem* folder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(WidenPath(startFolder).c_str(), nullptr, IID_IShellItem, (void**)&folder))) {
                dialog->SetFolder(folder);
                folder->Release();
            }
        }
        // the editor's window (still in front: the button was just clicked) owns the dialog, so it stays on top
        HRESULT shown = dialog->Show(GetForegroundWindow());
        if (SUCCEEDED(shown)) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    picked = NarrowPath(path);
                    CoTaskMemFree(path);
                    result = picked.empty() ? PickResult::Cancelled : PickResult::Picked;
                }
                item->Release();
            }
        } else {
            result = PickResult::Cancelled;                       // closed (ERROR_CANCELLED) or failed
        }
        dialog->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}

} // namespace Platform
} // namespace BE
