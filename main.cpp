// main.cpp: the standalone exe. It runs the mod code from mod.wh.cpp,
// adds a tray icon, autostart, and the settings window.
#define UNICODE
#define _UNICODE
#define INITGUID
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#define MWI_EXE            // turns on the GPU renderer parts of mod.wh.cpp
#include <windows.h>
#include <shellapi.h>
#include <vector>
#include <string>
#include "shim.h"

// The shader bytes and their lengths (g_vsBytes, g_vsLen, g_psBytes, g_psLen)
// are made by build.yml in shader_data.cpp and linked in, like html_data.cpp.
#include "mod.wh.cpp"
#include "settings_window.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")

static const UINT WM_TRAY = WM_APP + 1;
static UINT g_taskbarCreated = 0;
static NOTIFYICONDATAW g_nid = {};
static FILETIME g_lastWrite = {};
static HINSTANCE g_inst = nullptr;

static const wchar_t* TASK_NAME = L"MonitorWindowIcons";

// First start: write every default value into settings.ini.
static void EnsureSettingsFile() {
    std::wstring path = SettingsPath();
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    for (auto& d : g_defaults)
        WritePrivateProfileStringW(L"settings", d.key, d.value, path.c_str());
}

// New settings that an older settings.ini does not have yet are added with their default.
static void AddMissingSettings() {
    std::wstring path = SettingsPath();
    for (auto& d : g_defaults) {
        wchar_t tmp[8] = {};
        // the marker string tells us the key is really missing
        GetPrivateProfileStringW(L"settings", d.key, L"\x01missing", tmp, 8, path.c_str());
        if (tmp[0] == 1)
            WritePrivateProfileStringW(L"settings", d.key, d.value, path.c_str());
    }
}

// True when settings.ini was changed (by the settings window or by hand).
static bool SettingsChanged() {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(SettingsPath().c_str(), GetFileExInfoStandard, &a))
        return false;
    if (CompareFileTime(&a.ftLastWriteTime, &g_lastWrite) == 0) return false;
    g_lastWrite = a.ftLastWriteTime;
    return true;
}

// Runs schtasks.exe hidden and returns its exit code.
static DWORD RunSchtasks(const std::wstring& args) {
    std::wstring cmd = L"schtasks.exe " + args;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return 9999;
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 9999;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code;
}

static bool AutostartEnabled() {
    return RunSchtasks(std::wstring(L"/Query /TN ") + TASK_NAME) == 0;
}

// The task runs with normal user rights (LIMITED), never as administrator.
static void SetAutostart(bool on) {
    if (on) {
        WCHAR p[MAX_PATH];
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        std::wstring a = std::wstring(L"/Create /F /RL LIMITED /SC ONLOGON /TN ") +
                         TASK_NAME + L" /TR \"\\\"" + p + L"\\\"\"";
        RunSchtasks(a);
    } else {
        RunSchtasks(std::wstring(L"/Delete /F /TN ") + TASK_NAME);
    }
}

// If the task exists but points to an old exe location, rewrite it for this location.
static void RefreshAutostartPath() {
    if (AutostartEnabled()) SetAutostart(true);
}

static void AddTrayIcon(HWND hwnd) {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    wcscpy(g_nid.szTip, L"Monitor Window Icons");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_taskbarCreated) {
        // Explorer restarted: only the tray icon needs to come back.
        AddTrayIcon(hwnd);
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        // The settings window and the settings file both end up here.
        if (SettingsChanged()) Wh_ModSettingsChanged();
        return 0;
    case WM_TRAY:
        if (lp == WM_RBUTTONUP) {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, L"Open settings");
            bool wasOn = AutostartEnabled();
            AppendMenuW(m, MF_STRING | (wasOn ? MF_CHECKED : 0), 3, L"Start with Windows");
            AppendMenuW(m, MF_STRING, 4, L"Open settings file");
            AppendMenuW(m, MF_STRING, 2, L"Exit");
            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_BOTTOMALIGN,
                                     pt.x, pt.y, 0, hwnd, nullptr);
            PostMessageW(hwnd, WM_NULL, 0, 0);
            DestroyMenu(m);
            if (cmd == 1) OpenSettingsWindow(g_inst);
            if (cmd == 3) SetAutostart(!wasOn);
            if (cmd == 4)
                ShellExecuteW(nullptr, L"open", SettingsPath().c_str(),
                              nullptr, nullptr, SW_SHOWNORMAL);
            if (cmd == 2) DestroyWindow(hwnd);
        } else if (lp == WM_LBUTTONDBLCLK) {
            OpenSettingsWindow(g_inst);
        }
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    g_inst = inst;
    // The mod thread sets its own per monitor DPI awareness. This one is for the tray window.
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    HANDLE mx = CreateMutexW(nullptr, TRUE, L"MonitorWindowIconsStandalone");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    EnsureSettingsFile();
    AddMissingSettings();
    SettingsChanged();
    RefreshAutostartPath();
    if (!Wh_ModInit()) return 1;

    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"MonitorWindowIconsMain";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, inst, nullptr);
    AddTrayIcon(hwnd);
    SetTimer(hwnd, 1, 2000, nullptr);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    Wh_ModUninit();
    CloseHandle(mx);
    return 0;
}
