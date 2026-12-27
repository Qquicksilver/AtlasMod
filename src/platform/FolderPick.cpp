// Native Win32 folder dialog. Deliberately free of Geode/cocos headers.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shlobj.h>

#include "FolderPick.hpp"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")

namespace {
    std::wstring toWide(std::string const& s) {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        if (n <= 0) return {};
        std::wstring w(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
        return w;
    }

    std::string toUtf8(wchar_t const* w) {
        if (!w) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        if (n <= 1) return {};
        std::string s(static_cast<size_t>(n - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        return s;
    }
}

namespace atlas::platform {
    std::optional<std::string> pickFolder(std::string const& startDirUtf8) {
        // GD's thread already has COM initialised in most setups; S_FALSE / RPC_E_CHANGED_MODE are fine too.
        HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        bool uninit = SUCCEEDED(initHr); // only balance our own successful init

        std::optional<std::string> result;
        IFileOpenDialog* dialog = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
        if (SUCCEEDED(hr) && dialog) {
            DWORD options = 0;
            if (SUCCEEDED(dialog->GetOptions(&options))) {
                dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            }
            dialog->SetTitle(L"Choose a folder with music for Atlas");

            if (!startDirUtf8.empty()) {
                auto wide = toWide(startDirUtf8);
                IShellItem* folder = nullptr;
                if (!wide.empty() && SUCCEEDED(SHCreateItemFromParsingName(wide.c_str(), nullptr, IID_PPV_ARGS(&folder))) && folder) {
                    dialog->SetFolder(folder);
                    folder->Release();
                }
            }

            if (SUCCEEDED(dialog->Show(GetActiveWindow()))) { // fails with HRESULT_FROM_WIN32(ERROR_CANCELLED) when cancelled
                IShellItem* item = nullptr;
                if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                        auto utf8 = toUtf8(path);
                        if (!utf8.empty()) result = std::move(utf8);
                        CoTaskMemFree(path);
                    }
                    item->Release();
                }
            }
            dialog->Release();
        }

        if (uninit) CoUninitialize();
        return result;
    }
}
