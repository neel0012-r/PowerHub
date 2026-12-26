// ==WindhawkMod==
// @id              powerhub
// @name            PowerHub
// @description     Native Windows 11 Settings-style Power Utility — Real App Icons, 3x3 Screen Border Gestures (FPS-safe), Per-App Boss Key Presets with NumLock Safety, Inline Phrase Replace, Live Window Opacity & Pin.
// @version         1.2.0
// @author          neel0012-r
// @github          https://github.com/neel0012-r
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdi32 -lcomdlg32 -lole32 -loleaut32 -lshell32 -ldwmapi -ld2d1 -ldwrite -lshcore -ladvapi32 -lpsapi -luuid
// @license         MIT
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# PowerHub — Native Windows 11 Power Utility

A lightweight, native C++ Windhawk utility crafted to match the official
**Windows 11 Settings** app: seamless **Mica Alt** window frame, crisp real app
icons, authentic Fluent 2 typography and buttons, smooth inertial scrolling with
draggable scrollbars, and automatic Dark/Light & Accent Color sync.

All settings auto-save to `%APPDATA%\PowerHub\config.ini`.

## Open Dashboard
Press **Ctrl + Alt + S** (customizable in both **PowerHub Settings** and
**Windhawk Settings**) anywhere in Windows.

## Pages

### 1. Screen Border
- **Interactive 3x3 Monitor Bezel Grid**: Full Left, Right, Top, and Bottom edges
  plus 4 tight 24px corners. Defaults: Left Edge = **Tab Switcher**
  (`Up = Space`, `Down = Alt+Tab`, 150ms cooldown), Right Edge = **Volume**
  (`±2%` per tick).
- **FPS-Safe**: Automatically pauses gestures when cursor is hidden in games.
- **Taskbar Middle-Click**: **Mute System Audio** (default), **Task View**,
  **Custom Shortcut**, or **Off**.

### 2. Boss Key (Per-App Presets)
- **Real App Icons**: Displays native high-resolution icons for every active,
  installed, and configured app.
- **Clean Separate Key Badges**: Clearly shows **`Hide`** and **`Unhide`** keys
  (supports `Up/Down/Left/Right Arrow`, Numpad, combos, and mouse buttons).
- **NumLock Safety**: Require `NumLock OFF` or `NumLock ON` before unhiding.
- **Stealth**: Zero popups when hiding or restoring, keys pass through normally
  when a rule does not apply, and all hidden windows auto-restore cleanly on
  mod unload.

### 3. Phrase Replace
- Clean inline-editable table with **On/Off** toggles, click-to-edit **Trigger**
  and **Replacement** cells, dynamic `{DATE}` and `{TIME}` tokens, and a default
  example (`,,g` → `your gmail here`, turned **Off** by default).

### 4. Settings
- Grouped sections: **General**, **Window utilities** (`Alt + Wheel` opacity
  `5%–100%`, `ScrollLock` Always-On-Top pin, HUD Toasts), **Behavior**
  (FPS-Safe Mode, Phrase Replace Engine, Border Trigger Width), and **About**.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- dashboardHotkey: "Ctrl+Alt+S"
  $name: Dashboard Hotkey
  $description: Global shortcut to show or hide the PowerHub window. Syncs with PowerHub's in-app hotkey setting.
  $options:
  - "Ctrl+Alt+S": Ctrl + Alt + S
  - "Ctrl+Alt+P": Ctrl + Alt + P
  - "Alt+Space": Alt + Space
  - "Win+Shift+P": Win + Shift + P
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellscalingapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <psapi.h>
#include <tlhelp32.h>

#ifndef WM_DWMCOLORIZATIONCOLORCHANGED
#define WM_DWMCOLORIZATIONCOLORCHANGED 0x0320
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace PowerHub {

// =============================================================================
// CONSTANTS & TYPES
// =============================================================================

constexpr wchar_t kHubClass[]   = L"PowerHub_WinUI3_MainWindow";
constexpr wchar_t kToastClass[] = L"PowerHub_WinUI3_Toast";
constexpr wchar_t kVersionStr[] = L"v1.2.0";

constexpr UINT kMsgToggleHub     = WM_APP + 101;
constexpr UINT kMsgShutdown      = WM_APP + 103;
constexpr UINT kMsgReloadModCfg  = WM_APP + 104;
constexpr UINT kMsgBossKeyEvent  = WM_APP + 105;
constexpr UINT kMsgKeyCaptured   = WM_APP + 106;
constexpr UINT kMsgOpacityStep   = WM_APP + 107;
constexpr UINT kMsgScrollLockPin = WM_APP + 108;
constexpr UINT kMsgEdgeWheel     = WM_APP + 109;
constexpr UINT kMsgTaskbarMid    = WM_APP + 110;
constexpr UINT kMsgExpandPhrase  = WM_APP + 111;

constexpr UINT_PTR kTimerAnim  = 1;
constexpr UINT_PTR kTimerToast = 2;
constexpr int kEditCtrlId      = 4101;

// Custom virtual-key codes for mouse buttons in Boss Key bindings
constexpr int kVkMouseMid = 0x104;
constexpr int kVkMouseX1  = 0x105;
constexpr int kVkMouseX2  = 0x106;

// Modifier bitmasks
constexpr int kModCtrl  = 1;
constexpr int kModShift = 2;
constexpr int kModAlt   = 4;
constexpr int kModWin   = 8;

// DWM attributes (Windows 11)
constexpr DWORD kDwmwaCloak       = 13;
constexpr DWORD kDwmwaDarkMode    = 20;
constexpr DWORD kDwmwaCornerPref  = 33;
constexpr DWORD kDwmwaBorderColor = 34;
constexpr DWORD kDwmwaBackdrop    = 38;
constexpr DWORD kDwmCornerRound   = 2;
constexpr DWORD kDwmBackdropMica  = 2;
constexpr DWORD kDwmBackdropTrans = 3;
constexpr DWORD kDwmBackdropTab   = 4;
constexpr DWORD kDwmColorDefault  = 0xFFFFFFFF;

enum CaptureTarget : int {
    CAP_NONE           = 0,
    CAP_BOSS_HIDE      = 1,
    CAP_BOSS_UNHIDE    = 2,
    CAP_TASKBAR_CUSTOM = 3,
    CAP_DASH_HOTKEY    = 4,
};

enum EditColumn : int {
    EDIT_NONE       = 0,
    EDIT_PHRASE_IN  = 1,
    EDIT_PHRASE_OUT = 2,
    EDIT_BOSS_NAME  = 4,
    EDIT_APP_SEARCH = 5,
};

enum ZoneId : int {
    ZONE_TOP_LEFT   = 0,
    ZONE_TOP_EDGE   = 1,
    ZONE_TOP_RIGHT  = 2,
    ZONE_LEFT_EDGE  = 3,
    ZONE_RIGHT_EDGE = 4,
    ZONE_BOT_LEFT   = 5,
    ZONE_BOT_EDGE   = 6,
    ZONE_BOT_RIGHT  = 7,
    ZONE_COUNT      = 8
};

enum WheelPreset : int {
    WP_OFF        = 0,
    WP_VOLUME     = 1,
    WP_MEDIA      = 2,
    WP_TAB        = 3,
    WP_SWITCH_WIN = 4,
    WP_VDESKTOP   = 5,
    WP_PAGE       = 6,
    WP_HOME_END   = 7,
    WP_COUNT      = 8
};

enum TaskbarMidAction : int {
    TM_OFF      = 0,
    TM_MUTE     = 1,
    TM_TASKVIEW = 2,
    TM_CUSTOM   = 3,
    TM_COUNT    = 4
};

enum NumLockRule : int {
    NL_ANY         = 0,
    NL_REQUIRE_OFF = 1,
    NL_REQUIRE_ON  = 2
};

enum ThemeMode : int {
    THEME_AUTO  = 0,
    THEME_DARK  = 1,
    THEME_LIGHT = 2
};

enum PageId : int {
    PAGE_BORDER   = 0,
    PAGE_BOSS     = 1,
    PAGE_PHRASE   = 2,
    PAGE_SETTINGS = 3
};

enum BossViewMode : int {
    BVM_MAIN          = 0,
    BVM_PICK_APP      = 1,
    BVM_CONFIG_PRESET = 2
};

enum ControlId : int {
    CID_NONE = 0,

    // Sidebar
    CID_STATUS_PILL = 10,
    CID_NAV_TAB     = 20,

    // Screen Border page
    CID_GRID_ZONE          = 100,
    CID_ZONE_ENABLE        = 101,
    CID_ZONE_PRESET_DD     = 102,
    CID_TASKBAR_MID_DD     = 103,
    CID_TASKBAR_CUSTOM_KEY = 104,

    // Boss Key — Main view
    CID_BOSS_MUTE          = 200,
    CID_BOSS_PAUSE         = 201,
    CID_BOSS_ADD_APP       = 202,
    CID_BOSS_RESTORE_ALL   = 203,
    CID_BOSS_PRESET_TOGGLE = 204,
    CID_BOSS_PRESET_EDIT   = 205,
    CID_BOSS_PRESET_DELETE = 206,

    // Boss Key — Step 1: Pick App
    CID_BOSS_PICK_BACK          = 210,
    CID_BOSS_PICK_TAB_ACTIVE    = 211,
    CID_BOSS_PICK_TAB_INSTALLED = 212,
    CID_BOSS_PICK_CUSTOM_EXE    = 213,
    CID_BOSS_PICK_ITEM          = 214,
    CID_BOSS_PICK_SEARCH        = 215,
    CID_BOSS_PICK_SEARCH_CLEAR  = 216,

    // Boss Key — Step 2: Configure Preset
    CID_BOSS_CFG_BACK         = 220,
    CID_BOSS_CFG_HIDE_KEY     = 221,
    CID_BOSS_CFG_UNHIDE_KEY   = 222,
    CID_BOSS_CFG_NUMLOCK_DD   = 223,
    CID_BOSS_CFG_SUBMIT       = 224,
    CID_BOSS_CFG_CANCEL       = 225,
    CID_BOSS_CFG_NAME         = 226,
    CID_BOSS_CFG_HIDE_CLEAR   = 227,
    CID_BOSS_CFG_UNHIDE_CLEAR = 228,
    CID_BOSS_BREADCRUMB_MAIN  = 229,

    // Phrase Replace page
    CID_PHRASE_ADD      = 300,
    CID_PHRASE_TOGGLE   = 301,
    CID_PHRASE_EDIT_IN  = 302,
    CID_PHRASE_EDIT_OUT = 303,
    CID_PHRASE_DELETE   = 304,

    // Settings page
    CID_SET_ALT_OPACITY = 400,
    CID_SET_SCROLL_PIN  = 401,
    CID_SET_FPS_SAFE    = 402,
    CID_SET_TOASTS      = 403,
    CID_SET_PHRASES_EN  = 404,
    CID_SET_SENS_SLIDER = 405,
    CID_SET_THEME_DD    = 406,
    CID_SET_OPEN_CFG    = 407,
    CID_SET_DASH_HOTKEY = 408,
    CID_SET_RESTORE_ALL = 409,

    // Interactive scrollbar (aux = page/view id: 1=boss, 2=picker, 3=phrase, 4=settings)
    CID_SCROLLBAR_TRACK = 800,
    CID_SCROLLBAR_THUMB = 801,

    // Dropdown hover key
    CID_DD_ITEM = 900,
};

struct PhraseEntry {
    bool enabled = true;
    std::wstring input;
    std::wstring output;
};

struct BossPreset {
    bool enabled = true;
    std::wstring exeName;       // lowercase e.g. L"chrome.exe"
    std::wstring displayName;   // e.g. L"Google Chrome"
    std::wstring exePath;       // optional full path for fast icon loading
    int hideKeyVk = 0;
    int hideKeyMods = 0;
    int unhideKeyVk = 0;
    int unhideKeyMods = 0;
    int numLockRule = NL_ANY;
};

struct AppCandidate {
    std::wstring exeName;
    std::wstring displayName;
    std::wstring exePath;
};

struct RawIconPixels {
    int width = 0;
    int height = 0;
    std::vector<UINT32> bgra; // premultiplied BGRA
    bool valid = false;
};

struct HubConfig {
    bool paused = false;

    bool zoneEnabled[ZONE_COUNT] = {
        false, false, false, true, true, false, false, false
    };
    int zonePreset[ZONE_COUNT] = {
        WP_OFF, WP_OFF, WP_OFF, WP_SWITCH_WIN, WP_VOLUME, WP_OFF, WP_OFF, WP_OFF
    };

    int taskbarMidAction  = TM_MUTE;
    int taskbarCustomVk   = 'Z';
    int taskbarCustomMods = kModCtrl | kModShift;
    int edgeSensitivityPx = 6;
    bool fpsSafeMode      = true;

    bool enableAltScrollOpacity = true;
    bool enableScrollLockPin    = true;
    bool showHudToasts          = true;
    int themeMode               = THEME_AUTO;
    int dashHotkeyVk            = 'S';
    int dashHotkeyMods          = kModCtrl | kModAlt;

    bool bossAutoMute  = true;
    bool bossAutoPause = true;
    std::vector<BossPreset> bossPresets;

    bool enablePhrases = true;
    std::vector<PhraseEntry> phrases;
};

struct ModSettings {
    int dashHotkeyVk   = 'S';
    int dashHotkeyMods = kModCtrl | kModAlt;
    UINT64 revision    = 0;
};

struct OpacityState {
    int percent       = 100;
    bool addedLayered = false;
};

struct HitControl {
    D2D1_RECT_F rect{};
    int id  = 0;
    int aux = 0;
};

struct ScrollBarMetrics {
    bool visible = false;
    int viewId   = 0; // 1=boss, 2=picker, 3=phrase, 4=settings
    D2D1_RECT_F track{};
    D2D1_RECT_F thumb{};
    float maxScroll = 0.0f;
};

struct DropdownState {
    bool open      = false;
    int targetId   = 0;
    D2D1_RECT_F anchorRect{};
    D2D1_RECT_F menuRect{};
    std::vector<std::wstring> items;
    int selectedIdx = 0;
    int hoverIdx    = -1;
};

// =============================================================================
// GLOBALS
// =============================================================================

std::atomic<bool> g_stop{false};
HANDLE g_uiThread   = nullptr;
DWORD g_uiThreadId  = 0;
HWND g_hwndHub      = nullptr;
HWND g_hwndToast    = nullptr;

std::mutex g_modCfgMutex;
ModSettings g_modCfg;

std::mutex g_hookCfgMutex;
std::shared_ptr<const HubConfig> g_hookCfgPtr;

std::mutex g_hiddenMirrorMutex;
std::set<std::wstring> g_hiddenExeMirror;

std::atomic<bool> g_capturingKey{false};
std::atomic<int>  g_captureTarget{CAP_NONE};
std::atomic<bool> g_clearTypedBuf{false};
std::atomic<bool> g_keyDownReset{false};

std::wstring g_typedBuffer;

// =============================================================================
// SMALL RAII & HELPERS
// =============================================================================

template <typename T>
static void SafeRelease(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

static std::wstring ToLower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

static std::wstring Trim(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

static bool ReadRegStringSafe(HKEY hKey, PCWSTR subKey, PCWSTR valName, std::wstring& out) {
    wchar_t buf[512] = {};
    DWORD cb = sizeof(buf);
    if (RegGetValueW(hKey, subKey, valName,
                     RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                     nullptr, buf, &cb) == ERROR_SUCCESS && buf[0] != L'\0') {
        out = buf;
        return true;
    }
    return false;
}

static std::wstring CleanExeFullPath(const std::wstring& raw) {
    std::wstring s = Trim(raw);
    if (s.empty()) return L"";
    if (s.front() == L'"') {
        size_t q = s.find(L'"', 1);
        if (q != std::wstring::npos) s = s.substr(1, q - 1);
    } else {
        size_t comma = s.find(L',');
        if (comma != std::wstring::npos) s = s.substr(0, comma);
        std::wstring low = ToLower(s);
        size_t exePos = low.find(L".exe");
        if (exePos != std::wstring::npos) s = s.substr(0, exePos + 4);
    }
    s = Trim(s);
    wchar_t exp[MAX_PATH * 2] = {};
    if (ExpandEnvironmentStringsW(s.c_str(), exp, ARRAYSIZE(exp)) > 0) {
        s = exp;
    }
    return s;
}

static std::wstring ExtractExeFromPath(const std::wstring& raw) {
    std::wstring s = CleanExeFullPath(raw);
    if (s.empty()) return L"";
    size_t slash = s.find_last_of(L"\\/");
    std::wstring fn = (slash == std::wstring::npos) ? s : s.substr(slash + 1);
    std::wstring lower = ToLower(fn);
    if (lower.size() > 4 && lower.substr(lower.size() - 4) == L".exe") {
        return lower;
    }
    return L"";
}

static std::wstring GetProcessFullPath(DWORD pid) {
    if (!pid) return L"";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"";
    wchar_t path[MAX_PATH * 2] = {};
    DWORD len = ARRAYSIZE(path);
    std::wstring out;
    if (QueryFullProcessImageNameW(h, 0, path, &len)) {
        out = path;
    }
    CloseHandle(h);
    return out;
}

static std::wstring GetProcessExeName(DWORD pid) {
    std::wstring full = GetProcessFullPath(pid);
    if (full.empty()) return L"";
    size_t slash = full.find_last_of(L"\\/");
    return ToLower(slash == std::wstring::npos ? full : full.substr(slash + 1));
}

static std::wstring FindRunningExePath(const std::wstring& exeLower) {
    if (exeLower.empty()) return L"";
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return L"";
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    std::wstring found;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeLower.c_str()) == 0) {
                found = GetProcessFullPath(pe.th32ProcessID);
                if (!found.empty()) break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static std::wstring ResolveExePath(const std::wstring& exeLower, const std::wstring& hintPath = L"") {
    if (!hintPath.empty() && GetFileAttributesW(hintPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return hintPath;
    }
    if (exeLower.empty()) return L"";

    // 1. Check currently running process (instant for active apps like Chrome, Antigravity, SumatraPDF)
    std::wstring running = FindRunningExePath(exeLower);
    if (!running.empty()) return running;

    // 2. App Paths registry (HKCU then HKLM)
    const HKEY roots[2] = {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
    std::wstring sub = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\" + exeLower;
    for (HKEY root : roots) {
        std::wstring regPath;
        if (ReadRegStringSafe(root, sub.c_str(), nullptr, regPath)) {
            std::wstring cleaned = CleanExeFullPath(regPath);
            if (!cleaned.empty() && GetFileAttributesW(cleaned.c_str()) != INVALID_FILE_ATTRIBUTES) {
                return cleaned;
            }
        }
    }

    // 3. Uninstall DisplayIcon scan for exact exe name
    const struct { HKEY root; PCWSTR key; } kUninst[] = {
        {HKEY_CURRENT_USER,  L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
        {HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"},
    };
    for (const auto& u : kUninst) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(u.root, u.key, 0, KEY_READ, &hKey) != ERROR_SUCCESS) continue;
        wchar_t subName[256] = {};
        DWORD idx = 0;
        while (true) {
            DWORD sz = ARRAYSIZE(subName);
            if (RegEnumKeyExW(hKey, idx++, subName, &sz, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            std::wstring di;
            if (ReadRegStringSafe(hKey, subName, L"DisplayIcon", di)) {
                std::wstring cleaned = CleanExeFullPath(di);
                if (ToLower(ExtractExeFromPath(cleaned)) == exeLower &&
                    GetFileAttributesW(cleaned.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    RegCloseKey(hKey);
                    return cleaned;
                }
            }
        }
        RegCloseKey(hKey);
    }

    // 4. PATH / System32 lookup
    wchar_t foundBuf[MAX_PATH] = {};
    if (SearchPathW(nullptr, exeLower.c_str(), nullptr, MAX_PATH, foundBuf, nullptr) > 0) {
        return foundBuf;
    }

    return L"";
}

// =============================================================================
// REAL APP ICON EXTRACTION -> PREMULTIPLIED BGRA PIXELS
// =============================================================================

static RawIconPixels HBitmapToPremulBgra(HBITMAP hbmp) {
    RawIconPixels out;
    if (!hbmp) return out;
    BITMAP bm{};
    if (!GetObjectW(hbmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return out;

    int w = bm.bmWidth;
    int h = bm.bmHeight;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    std::vector<UINT32> raw(static_cast<size_t>(w) * h);
    HDC dc = GetDC(nullptr);
    int lines = GetDIBits(dc, hbmp, 0, static_cast<UINT>(h), raw.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (lines <= 0) return out;

    bool anyAlpha = false;
    for (UINT32 px : raw) {
        if ((px >> 24) != 0) { anyAlpha = true; break; }
    }
    if (!anyAlpha) {
        for (UINT32& px : raw) {
            if ((px & 0x00FFFFFFu) != 0) px |= 0xFF000000u;
        }
    }

    // Ensure premultiplied alpha for Direct2D
    for (UINT32& px : raw) {
        UINT32 a = (px >> 24) & 0xFF;
        UINT32 r = (px >> 16) & 0xFF;
        UINT32 g = (px >> 8) & 0xFF;
        UINT32 b = px & 0xFF;
        if (a < 255 && (r > a || g > a || b > a)) {
            r = (r * a + 127) / 255;
            g = (g * a + 127) / 255;
            b = (b * a + 127) / 255;
            px = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }

    out.width = w;
    out.height = h;
    out.bgra = std::move(raw);
    out.valid = true;
    return out;
}

static RawIconPixels HIconToPremulBgra(HICON hicon, int size) {
    RawIconPixels out;
    if (!hicon || size <= 0) return out;

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);
    if (!memDC) return out;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(memDC);
        return out;
    }

    std::fill_n(static_cast<UINT32*>(bits), static_cast<size_t>(size) * size, 0u);
    HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(memDC, dib));
    DrawIconEx(memDC, 0, 0, hicon, size, size, 0, nullptr, DI_NORMAL);
    GdiFlush();

    std::vector<UINT32> pixels(static_cast<size_t>(size) * size);
    memcpy(pixels.data(), bits, pixels.size() * sizeof(UINT32));

    SelectObject(memDC, oldBmp);
    DeleteObject(dib);
    DeleteDC(memDC);

    bool anyAlpha = false;
    for (UINT32 px : pixels) {
        if ((px >> 24) != 0) { anyAlpha = true; break; }
    }
    if (!anyAlpha) return out;

    for (UINT32& px : pixels) {
        UINT32 a = (px >> 24) & 0xFF;
        UINT32 r = (px >> 16) & 0xFF;
        UINT32 g = (px >> 8) & 0xFF;
        UINT32 b = px & 0xFF;
        if (a < 255 && (r > a || g > a || b > a)) {
            r = (r * a + 127) / 255;
            g = (g * a + 127) / 255;
            b = (b * a + 127) / 255;
            px = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }

    out.width = size;
    out.height = size;
    out.bgra = std::move(pixels);
    out.valid = true;
    return out;
}

static RawIconPixels ExtractExeIconPixels(const std::wstring& exeLower, const std::wstring& hintPath) {
    RawIconPixels out;
    std::wstring path = ResolveExePath(exeLower, hintPath);
    if (path.empty()) return out;

    // 1. High-resolution Shell Image Factory (crisp 64x64 Windows 11 native icons)
    IShellItemImageFactory* factory = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))) && factory) {
        HBITMAP hbmp = nullptr;
        SIZE sz{64, 64};
        if (SUCCEEDED(factory->GetImage(sz, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hbmp)) && hbmp) {
            out = HBitmapToPremulBgra(hbmp);
            DeleteObject(hbmp);
        }
        factory->Release();
        if (out.valid) return out;
    }

    // 2. SHGetFileInfo fallback
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) && sfi.hIcon) {
        out = HIconToPremulBgra(sfi.hIcon, 48);
        DestroyIcon(sfi.hIcon);
        if (out.valid) return out;
    }

    // 3. ExtractIconExW fallback
    HICON hLarge = nullptr;
    if (ExtractIconExW(path.c_str(), 0, &hLarge, nullptr, 1) > 0 && hLarge) {
        out = HIconToPremulBgra(hLarge, 48);
        DestroyIcon(hLarge);
    }
    return out;
}

// =============================================================================
// DISPLAY LABELS & KEY NAMES (PROPER ARROW KEYS!)
// =============================================================================

static std::wstring GetZoneTitle(int z) {
    switch (z) {
        case ZONE_TOP_LEFT:   return L"Top Left Corner";
        case ZONE_TOP_EDGE:   return L"Top Edge";
        case ZONE_TOP_RIGHT:  return L"Top Right Corner";
        case ZONE_LEFT_EDGE:  return L"Left Edge";
        case ZONE_RIGHT_EDGE: return L"Right Edge";
        case ZONE_BOT_LEFT:   return L"Bottom Left Corner";
        case ZONE_BOT_EDGE:   return L"Bottom Edge";
        case ZONE_BOT_RIGHT:  return L"Bottom Right Corner";
        default:              return L"Border";
    }
}

static std::wstring GetWheelPresetName(int p) {
    switch (p) {
        case WP_OFF:        return L"Off";
        case WP_VOLUME:     return L"Volume";
        case WP_MEDIA:      return L"Media Tracks";
        case WP_TAB:        return L"Browser Tabs";
        case WP_SWITCH_WIN: return L"Tab Switcher";
        case WP_VDESKTOP:   return L"Virtual Desktop";
        case WP_PAGE:       return L"Page Up / Down";
        case WP_HOME_END:   return L"Home / End";
        default:            return L"Off";
    }
}

static std::wstring GetWheelPresetShort(int p) {
    switch (p) {
        case WP_VOLUME:     return L"Volume";
        case WP_MEDIA:      return L"Media";
        case WP_TAB:        return L"Tabs";
        case WP_SWITCH_WIN: return L"Switcher";
        case WP_VDESKTOP:   return L"Desktops";
        case WP_PAGE:       return L"PgUp/Dn";
        case WP_HOME_END:   return L"Home/End";
        default:            return L"";
    }
}

static std::wstring GetWheelPresetHint(int p) {
    switch (p) {
        case WP_VOLUME:     return L"Wheel Up: +2% volume  ·  Wheel Down: −2% volume";
        case WP_MEDIA:      return L"Wheel Up: Previous track  ·  Wheel Down: Next track";
        case WP_TAB:        return L"Wheel Up: Ctrl+Shift+Tab  ·  Wheel Down: Ctrl+Tab";
        case WP_SWITCH_WIN: return L"Wheel Up: Space  ·  Wheel Down: Alt+Tab (150ms cooldown)";
        case WP_VDESKTOP:   return L"Wheel Up: Previous desktop  ·  Wheel Down: Next desktop";
        case WP_PAGE:       return L"Wheel Up: Page Up  ·  Wheel Down: Page Down";
        case WP_HOME_END:   return L"Wheel Up: Home  ·  Wheel Down: End";
        default:            return L"No scroll action assigned to this zone.";
    }
}

static std::wstring GetTaskbarMidName(int a) {
    switch (a) {
        case TM_OFF:      return L"Off";
        case TM_MUTE:     return L"Mute System Audio";
        case TM_TASKVIEW: return L"Task View";
        case TM_CUSTOM:   return L"Custom Shortcut";
        default:          return L"Off";
    }
}

static std::wstring GetNumLockRuleName(int r) {
    switch (r) {
        case NL_REQUIRE_OFF: return L"Require NumLock OFF";
        case NL_REQUIRE_ON:  return L"Require NumLock ON";
        default:             return L"Any NumLock state";
    }
}

static std::wstring GetNumLockCaption(int r) {
    switch (r) {
        case NL_REQUIRE_OFF: return L"NumLock OFF";
        case NL_REQUIRE_ON:  return L"NumLock ON";
        default:             return L"";
    }
}

static std::wstring GetThemeName(int t) {
    switch (t) {
        case THEME_DARK:  return L"Dark";
        case THEME_LIGHT: return L"Light";
        default:          return L"System (Auto)";
    }
}

static bool IsMouseBindVk(int vk) {
    return vk == kVkMouseMid || vk == kVkMouseX1 || vk == kVkMouseX2;
}

static bool IsExtendedVk(WORD vk) {
    switch (vk) {
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_LEFT:  case VK_UP:   case VK_RIGHT: case VK_DOWN:
        case VK_INSERT: case VK_DELETE:
        case VK_LWIN:  case VK_RWIN: case VK_RMENU: case VK_RCONTROL:
        case VK_DIVIDE:
        case VK_MEDIA_NEXT_TRACK: case VK_MEDIA_PREV_TRACK:
        case VK_MEDIA_STOP: case VK_MEDIA_PLAY_PAUSE:
        case VK_VOLUME_MUTE: case VK_VOLUME_DOWN: case VK_VOLUME_UP:
            return true;
        default:
            return false;
    }
}

// Explicit clean key names — NEVER mislabels Arrow Down/Up/Left/Right as "Num 2/8/4/6"!
static std::wstring VkToName(int vk) {
    if (vk == 0) return L"Not set";
    if (vk == kVkMouseMid) return L"Mouse Middle";
    if (vk == kVkMouseX1)  return L"Mouse X1";
    if (vk == kVkMouseX2)  return L"Mouse X2";
    switch (vk) {
        case VK_UP:       return L"Up Arrow";
        case VK_DOWN:     return L"Down Arrow";
        case VK_LEFT:     return L"Left Arrow";
        case VK_RIGHT:    return L"Right Arrow";
        case VK_PAUSE:    return L"Pause";
        case VK_SCROLL:   return L"ScrollLock";
        case VK_INSERT:   return L"Insert";
        case VK_DELETE:   return L"Delete";
        case VK_HOME:     return L"Home";
        case VK_END:      return L"End";
        case VK_PRIOR:    return L"Page Up";
        case VK_NEXT:     return L"Page Down";
        case VK_ESCAPE:   return L"Esc";
        case VK_SPACE:    return L"Space";
        case VK_RETURN:   return L"Enter";
        case VK_TAB:      return L"Tab";
        case VK_BACK:     return L"Backspace";
        case VK_SUBTRACT: return L"Numpad -";
        case VK_ADD:      return L"Numpad +";
        case VK_MULTIPLY: return L"Numpad *";
        case VK_DIVIDE:   return L"Numpad /";
        case VK_DECIMAL:  return L"Numpad .";
        case VK_OEM_3:    return L"`";
        default: break;
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        return L"Numpad " + std::to_wstring(vk - VK_NUMPAD0);
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    LONG lp = static_cast<LONG>(scan << 16);
    if (IsExtendedVk(static_cast<WORD>(vk))) lp |= (1L << 24);
    wchar_t buf[64] = {};
    if (GetKeyNameTextW(lp, buf, 64) > 0) {
        return buf;
    }
    wchar_t hex[32] = {};
    swprintf_s(hex, L"VK 0x%02X", vk);
    return hex;
}

static std::wstring ShortcutToName(int mods, int vk) {
    if (vk == 0) return L"Not set";
    std::wstring s;
    if (!IsMouseBindVk(vk)) {
        if (mods & kModCtrl)  s += L"Ctrl+";
        if (mods & kModAlt)   s += L"Alt+";
        if (mods & kModShift) s += L"Shift+";
        if (mods & kModWin)   s += L"Win+";
    }
    s += VkToName(vk);
    return s;
}

static bool IsSystemDarkMode() {
    DWORD val = 1, sz = sizeof(val);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS) {
        return val == 0;
    }
    return false;
}

static bool IsWindows11OrNewer() {
    using FnRtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (!hNt) return false;
    auto fn = reinterpret_cast<FnRtlGetVersion>(GetProcAddress(hNt, "RtlGetVersion"));
    if (!fn) return false;
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    return fn(&vi) == 0 && vi.dwBuildNumber >= 22000;
}

static bool SupportsMicaAlt() {
    using FnRtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (!hNt) return false;
    auto fn = reinterpret_cast<FnRtlGetVersion>(GetProcAddress(hNt, "RtlGetVersion"));
    if (!fn) return false;
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    return fn(&vi) == 0 && vi.dwBuildNumber >= 22621;
}

static COLORREF GetWindowsAccentColor() {
    DWORD color = 0;
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&color, &opaque))) {
        return RGB((BYTE)((color >> 16) & 0xFF),
                   (BYTE)((color >> 8) & 0xFF),
                   (BYTE)(color & 0xFF));
    }
    return RGB(0, 103, 192);
}

static D2D1_COLOR_F ColorFromRGB(BYTE r, BYTE g, BYTE b, float a = 1.0f) {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

static D2D1_COLOR_F ColorFromCOLORREF(COLORREF cr, float a = 1.0f) {
    return ColorFromRGB(GetRValue(cr), GetGValue(cr), GetBValue(cr), a);
}

static D2D1_COLOR_F WithAlpha(D2D1_COLOR_F c, float a) { c.a = a; return c; }

static D2D1_COLOR_F Lighten(D2D1_COLOR_F c, float amount) {
    return D2D1::ColorF(
        std::min(1.0f, c.r + (1.0f - c.r) * amount),
        std::min(1.0f, c.g + (1.0f - c.g) * amount),
        std::min(1.0f, c.b + (1.0f - c.b) * amount), c.a);
}

static D2D1_COLOR_F Darken(D2D1_COLOR_F c, float amount) {
    return D2D1::ColorF(
        std::max(0.0f, c.r * (1.0f - amount)),
        std::max(0.0f, c.g * (1.0f - amount)),
        std::max(0.0f, c.b * (1.0f - amount)), c.a);
}

static D2D1_COLOR_F ColorLerp(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                        a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

static long long MakeCtrlKey(int cid, int aux) {
    return (static_cast<long long>(cid) << 32) | static_cast<unsigned int>(aux);
}

static bool PtInRectF(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

static D2D1_COLOR_F GetAppBadgeColor(const std::wstring& exeName, bool dark) {
    unsigned int h = 2166136261u;
    for (wchar_t c : exeName) { h ^= static_cast<unsigned int>(towlower(c)); h *= 16777619u; }
    static constexpr BYTE kPal[][3] = {
        {0, 120, 212}, {16, 137, 62}, {136, 23, 152}, {202, 80, 16},
        {0, 153, 188}, {194, 57, 179}, {74, 84, 89}, {135, 100, 184},
    };
    const auto& rgb = kPal[h % 8];
    return ColorFromRGB(rgb[0], rgb[1], rgb[2], dark ? 0.30f : 0.16f);
}

static D2D1_COLOR_F GetAppBadgeFg(const std::wstring& exeName, bool dark) {
    unsigned int h = 2166136261u;
    for (wchar_t c : exeName) { h ^= static_cast<unsigned int>(towlower(c)); h *= 16777619u; }
    static constexpr BYTE kDarkFg[][3] = {
        {96, 205, 255}, {108, 203, 95}, {214, 150, 255}, {255, 185, 128},
        {76, 212, 232}, {244, 158, 232}, {196, 205, 212}, {195, 175, 240},
    };
    static constexpr BYTE kLightFg[][3] = {
        {0, 95, 184}, {15, 123, 15}, {116, 14, 132}, {168, 62, 10},
        {0, 118, 146}, {152, 34, 138}, {64, 74, 79}, {104, 72, 152},
    };
    const auto& rgb = (dark ? kDarkFg : kLightFg)[h % 8];
    return ColorFromRGB(rgb[0], rgb[1], rgb[2], 1.0f);
}

static std::wstring GetConfigDir() {
    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
        std::wstring dir = std::wstring(appData) + L"\\PowerHub";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return L".";
}

static std::wstring GetConfigPath() { return GetConfigDir() + L"\\config.ini"; }

static std::wstring ExpandTokens(std::wstring text) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t dBuf[64] = {}, tBuf[64] = {};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, dBuf, 64, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, tBuf, 64);

    auto replaceAll = [](std::wstring& s, const std::wstring& from, const std::wstring& to) {
        size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::wstring::npos) {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replaceAll(text, L"{DATE}", dBuf);
    replaceAll(text, L"{TIME}", tBuf);
    return text;
}

static std::wstring PrettyExeName(const std::wstring& exeLower) {
    std::wstring base = exeLower;
    if (base.size() > 4 && base.substr(base.size() - 4) == L".exe") {
        base = base.substr(0, base.size() - 4);
    }
    static const struct { PCWSTR key; PCWSTR pretty; } kNames[] = {
        {L"msedge",            L"Microsoft Edge"},
        {L"chrome",            L"Google Chrome"},
        {L"thorium",           L"Thorium Browser"},
        {L"brave",             L"Brave Browser"},
        {L"firefox",           L"Firefox"},
        {L"sumatrapdf",        L"SumatraPDF"},
        {L"potplayermini64",   L"PotPlayer"},
        {L"potplayermini",     L"PotPlayer"},
        {L"minecraft.windows", L"Minecraft"},
        {L"robloxplayerbeta",  L"Roblox"},
        {L"hd-player",         L"MSI App Player"},
        {L"discord",           L"Discord"},
        {L"code",              L"Visual Studio Code"},
        {L"vscodium",          L"VSCodium"},
        {L"spotify",           L"Spotify"},
        {L"vlc",               L"VLC Media Player"},
        {L"telegram",          L"Telegram"},
        {L"whatsapp",          L"WhatsApp"},
        {L"notepad",           L"Notepad"},
        {L"systemsettings",    L"Settings"},
        {L"windowsterminal",   L"Windows Terminal"},
    };
    for (const auto& it : kNames) {
        if (base == it.key) return it.pretty;
    }
    if (!base.empty()) base[0] = static_cast<wchar_t>(towupper(base[0]));
    return base;
}

static bool IsSystemIgnoredExe(const std::wstring& exeLower) {
    return exeLower.empty() ||
           exeLower == L"explorer.exe" ||
           exeLower == L"shellexperiencehost.exe" ||
           exeLower == L"searchhost.exe" ||
           exeLower == L"startmenuexperiencehost.exe" ||
           exeLower == L"applicationframehost.exe" ||
           exeLower == L"textinputhost.exe" ||
           exeLower == L"lockapp.exe" ||
           exeLower == L"dwm.exe" ||
           exeLower == L"unins000.exe" ||
           exeLower == L"uninstall.exe" ||
           exeLower == L"msiexec.exe";
}

static bool IsCursorHiddenForFPS() {
    CURSORINFO ci{};
    ci.cbSize = sizeof(ci);
    return GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) == 0;
}

// =============================================================================
// INSTALLED APPS SCANNER (Preserves full exePath for real icons!)
// =============================================================================

static void ScanUninstallRegistry(HKEY root, PCWSTR subPath, std::map<std::wstring, AppCandidate>& out) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

    wchar_t subName[256] = {};
    DWORD idx = 0;
    while (true) {
        DWORD sz = ARRAYSIZE(subName);
        if (RegEnumKeyExW(hKey, idx++, subName, &sz, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY hSub = nullptr;
        if (RegOpenKeyExW(hKey, subName, 0, KEY_READ, &hSub) == ERROR_SUCCESS) {
            std::wstring dispName, dispIcon;
            if (ReadRegStringSafe(hSub, nullptr, L"DisplayName", dispName) &&
                ReadRegStringSafe(hSub, nullptr, L"DisplayIcon", dispIcon)) {
                std::wstring fullPath = CleanExeFullPath(dispIcon);
                std::wstring exe = ExtractExeFromPath(fullPath);
                if (!exe.empty() && !IsSystemIgnoredExe(exe) &&
                    exe.find(L"uninst") == std::wstring::npos &&
                    exe.find(L"setup") == std::wstring::npos &&
                    exe.find(L"update") == std::wstring::npos) {
                    if (out.find(exe) == out.end()) {
                        out[exe] = {exe, dispName, fullPath};
                    }
                }
            }
            RegCloseKey(hSub);
        }
    }
    RegCloseKey(hKey);
}

static void ScanAppPathsRegistry(HKEY root, std::map<std::wstring, AppCandidate>& out) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths",
                      0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

    wchar_t subName[256] = {};
    DWORD idx = 0;
    while (true) {
        DWORD sz = ARRAYSIZE(subName);
        if (RegEnumKeyExW(hKey, idx++, subName, &sz, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        std::wstring exe = ToLower(subName);
        if (exe.size() > 4 && exe.substr(exe.size() - 4) == L".exe" && !IsSystemIgnoredExe(exe)) {
            if (out.find(exe) == out.end()) {
                std::wstring defPath;
                ReadRegStringSafe(hKey, subName, nullptr, defPath);
                out[exe] = {exe, PrettyExeName(exe), CleanExeFullPath(defPath)};
            }
        }
    }
    RegCloseKey(hKey);
}

static std::vector<AppCandidate> EnumerateInstalledApps() {
    std::map<std::wstring, AppCandidate> found;
    ScanUninstallRegistry(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", found);
    ScanUninstallRegistry(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall", found);
    ScanUninstallRegistry(HKEY_CURRENT_USER,  L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", found);
    ScanAppPathsRegistry(HKEY_LOCAL_MACHINE, found);
    ScanAppPathsRegistry(HKEY_CURRENT_USER, found);

    std::vector<AppCandidate> list;
    list.reserve(found.size());
    for (auto& kv : found) list.push_back(std::move(kv.second));
    std::sort(list.begin(), list.end(), [](const AppCandidate& a, const AppCandidate& b) {
        return ToLower(a.displayName) < ToLower(b.displayName);
    });
    return list;
}

// =============================================================================
// SYSTEM ACTIONS: AUDIO, KEYS, ATOMIC INPUT
// =============================================================================

static void SendKeyCombo(const std::vector<WORD>& vks) {
    if (vks.empty()) return;
    std::vector<INPUT> inputs;
    inputs.reserve(vks.size() * 2);
    for (WORD vk : vks) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        if (IsExtendedVk(vk)) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        inputs.push_back(in);
    }
    for (auto it = vks.rbegin(); it != vks.rend(); ++it) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = *it;
        in.ki.dwFlags = KEYEVENTF_KEYUP | (IsExtendedVk(*it) ? KEYEVENTF_EXTENDEDKEY : 0);
        inputs.push_back(in);
    }
    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

static void SendBackspacesAndUnicode(size_t backspaceCount, const std::wstring& text) {
    std::vector<INPUT> inputs;
    inputs.reserve((backspaceCount + text.size()) * 2);
    for (size_t i = 0; i < backspaceCount; ++i) {
        INPUT d{}; d.type = INPUT_KEYBOARD; d.ki.wVk = VK_BACK; inputs.push_back(d);
        INPUT u = d; u.ki.dwFlags = KEYEVENTF_KEYUP; inputs.push_back(u);
    }
    for (wchar_t ch : text) {
        INPUT d{}; d.type = INPUT_KEYBOARD; d.ki.wScan = ch; d.ki.dwFlags = KEYEVENTF_UNICODE; inputs.push_back(d);
        INPUT u = d; u.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP; inputs.push_back(u);
    }
    if (!inputs.empty()) SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

static void SetSystemMute(bool mute, bool toggleOnly = false) {
    IMMDeviceEnumerator* pEnum = nullptr;
    IMMDevice* pDev = nullptr;
    IAudioEndpointVolume* pVol = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) && pEnum) {
        if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
            if (SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL,
                                         nullptr, reinterpret_cast<void**>(&pVol))) && pVol) {
                if (toggleOnly) {
                    BOOL cur = FALSE;
                    if (SUCCEEDED(pVol->GetMute(&cur))) pVol->SetMute(!cur, nullptr);
                } else {
                    pVol->SetMute(mute ? TRUE : FALSE, nullptr);
                }
                pVol->Release();
            }
            pDev->Release();
        }
        pEnum->Release();
    }
}

static float AdjustSystemVolume(float delta) {
    float newVol = -1.0f;
    IMMDeviceEnumerator* pEnum = nullptr;
    IMMDevice* pDev = nullptr;
    IAudioEndpointVolume* pVol = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) && pEnum) {
        if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
            if (SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL,
                                         nullptr, reinterpret_cast<void**>(&pVol))) && pVol) {
                float cur = 0.0f;
                if (SUCCEEDED(pVol->GetMasterVolumeLevelScalar(&cur))) {
                    newVol = std::clamp(cur + delta, 0.0f, 1.0f);
                    pVol->SetMasterVolumeLevelScalar(newVol, nullptr);
                    if (newVol > 0.0f) pVol->SetMute(FALSE, nullptr);
                }
                pVol->Release();
            }
            pDev->Release();
        }
        pEnum->Release();
    }
    return newVol;
}

// =============================================================================
// CONFIG PERSISTENCE (%APPDATA%\PowerHub\config.ini)
// =============================================================================

static void PublishHookConfig(const HubConfig& cfg) {
    auto snap = std::make_shared<HubConfig>(cfg);
    std::lock_guard<std::mutex> lock(g_hookCfgMutex);
    g_hookCfgPtr = std::move(snap);
}

static std::shared_ptr<const HubConfig> GetHookConfigSnapshot() {
    std::lock_guard<std::mutex> lock(g_hookCfgMutex);
    return g_hookCfgPtr;
}

static void AppendIniLine(std::wstring& secBuf, const std::wstring& key, const std::wstring& val) {
    secBuf.append(key);
    secBuf.push_back(L'=');
    secBuf.append(val);
    secBuf.push_back(L'\0');
}

static void SaveConfig(const HubConfig& cfg) {
    std::wstring path = GetConfigPath();
    auto wi = [](std::wstring& b, PCWSTR k, int v) { AppendIniLine(b, k, std::to_wstring(v)); };

    {
        std::wstring sec;
        wi(sec, L"Paused", cfg.paused ? 1 : 0);
        wi(sec, L"ThemeMode", cfg.themeMode);
        wi(sec, L"DashHotkeyVk", cfg.dashHotkeyVk);
        wi(sec, L"DashHotkeyMods", cfg.dashHotkeyMods);
        wi(sec, L"ShowHudToasts", cfg.showHudToasts ? 1 : 0);
        wi(sec, L"FpsSafeMode", cfg.fpsSafeMode ? 1 : 0);
        wi(sec, L"EdgeSensitivityPx", cfg.edgeSensitivityPx);
        wi(sec, L"TaskbarMidAction", cfg.taskbarMidAction);
        wi(sec, L"TaskbarCustomVk", cfg.taskbarCustomVk);
        wi(sec, L"TaskbarCustomMods", cfg.taskbarCustomMods);
        wi(sec, L"EnableAltScrollOpacity", cfg.enableAltScrollOpacity ? 1 : 0);
        wi(sec, L"EnableScrollLockPin", cfg.enableScrollLockPin ? 1 : 0);
        wi(sec, L"EnablePhrases", cfg.enablePhrases ? 1 : 0);
        sec.push_back(L'\0');
        WritePrivateProfileSectionW(L"General", sec.c_str(), path.c_str());
    }

    {
        std::wstring sec;
        for (int i = 0; i < ZONE_COUNT; ++i) {
            std::wstring sIdx = std::to_wstring(i);
            AppendIniLine(sec, L"ZoneEn_" + sIdx, std::to_wstring(cfg.zoneEnabled[i] ? 1 : 0));
            AppendIniLine(sec, L"ZonePr_" + sIdx, std::to_wstring(cfg.zonePreset[i]));
        }
        sec.push_back(L'\0');
        WritePrivateProfileSectionW(L"ScreenBorder", sec.c_str(), path.c_str());
    }

    {
        std::wstring sec;
        wi(sec, L"AutoMute", cfg.bossAutoMute ? 1 : 0);
        wi(sec, L"AutoPause", cfg.bossAutoPause ? 1 : 0);
        sec.push_back(L'\0');
        WritePrivateProfileSectionW(L"BossKey", sec.c_str(), path.c_str());
    }

    {
        std::wstring sec;
        wi(sec, L"Count", static_cast<int>(cfg.bossPresets.size()));
        for (size_t i = 0; i < cfg.bossPresets.size(); ++i) {
            std::wstring idx = std::to_wstring(i);
            const auto& p = cfg.bossPresets[i];
            AppendIniLine(sec, L"En_" + idx, std::to_wstring(p.enabled ? 1 : 0));
            AppendIniLine(sec, L"Exe_" + idx, p.exeName);
            AppendIniLine(sec, L"Name_" + idx, p.displayName);
            AppendIniLine(sec, L"Path_" + idx, p.exePath);
            AppendIniLine(sec, L"HideVk_" + idx, std::to_wstring(p.hideKeyVk));
            AppendIniLine(sec, L"HideMods_" + idx, std::to_wstring(p.hideKeyMods));
            AppendIniLine(sec, L"UnhideVk_" + idx, std::to_wstring(p.unhideKeyVk));
            AppendIniLine(sec, L"UnhideMods_" + idx, std::to_wstring(p.unhideKeyMods));
            AppendIniLine(sec, L"NumLock_" + idx, std::to_wstring(p.numLockRule));
        }
        sec.push_back(L'\0');
        WritePrivateProfileSectionW(L"BossPresets", sec.c_str(), path.c_str());
    }

    {
        std::wstring sec;
        wi(sec, L"Count", static_cast<int>(cfg.phrases.size()));
        for (size_t i = 0; i < cfg.phrases.size(); ++i) {
            std::wstring idx = std::to_wstring(i);
            AppendIniLine(sec, L"En_" + idx, std::to_wstring(cfg.phrases[i].enabled ? 1 : 0));
            AppendIniLine(sec, L"In_" + idx, cfg.phrases[i].input);
            AppendIniLine(sec, L"Out_" + idx, cfg.phrases[i].output);
        }
        sec.push_back(L'\0');
        WritePrivateProfileSectionW(L"Phrases", sec.c_str(), path.c_str());
    }

    PublishHookConfig(cfg);
}

static void LoadConfig(HubConfig& cfg) {
    std::wstring path = GetConfigPath();
    auto ri = [&](PCWSTR sec, PCWSTR key, int def) {
        return static_cast<int>(GetPrivateProfileIntW(sec, key, def, path.c_str()));
    };
    auto rs = [&](PCWSTR sec, PCWSTR key, PCWSTR def) {
        wchar_t buf[2048] = {};
        GetPrivateProfileStringW(sec, key, def, buf, ARRAYSIZE(buf), path.c_str());
        return std::wstring(buf);
    };

    cfg.paused                 = ri(L"General", L"Paused", 0) != 0;
    cfg.themeMode              = std::clamp(ri(L"General", L"ThemeMode", THEME_AUTO), 0, 2);
    cfg.dashHotkeyVk           = ri(L"General", L"DashHotkeyVk", 'S');
    cfg.dashHotkeyMods         = ri(L"General", L"DashHotkeyMods", kModCtrl | kModAlt);
    cfg.showHudToasts          = ri(L"General", L"ShowHudToasts", 1) != 0;
    cfg.fpsSafeMode            = ri(L"General", L"FpsSafeMode", 1) != 0;
    cfg.edgeSensitivityPx      = std::clamp(ri(L"General", L"EdgeSensitivityPx", 6), 3, 20);
    cfg.taskbarMidAction       = std::clamp(ri(L"General", L"TaskbarMidAction", TM_MUTE), 0, TM_COUNT - 1);
    cfg.taskbarCustomVk        = ri(L"General", L"TaskbarCustomVk", 'Z');
    cfg.taskbarCustomMods      = ri(L"General", L"TaskbarCustomMods", kModCtrl | kModShift);
    cfg.enableAltScrollOpacity = ri(L"General", L"EnableAltScrollOpacity", 1) != 0;
    cfg.enableScrollLockPin    = ri(L"General", L"EnableScrollLockPin", 1) != 0;
    cfg.enablePhrases          = ri(L"General", L"EnablePhrases", 1) != 0;

    bool defaultEn[ZONE_COUNT] = { false, false, false, true, true, false, false, false };
    int  defaultPr[ZONE_COUNT] = { WP_OFF, WP_OFF, WP_OFF, WP_SWITCH_WIN, WP_VOLUME, WP_OFF, WP_OFF, WP_OFF };
    for (int i = 0; i < ZONE_COUNT; ++i) {
        std::wstring sIdx = std::to_wstring(i);
        cfg.zoneEnabled[i] = ri(L"ScreenBorder", (L"ZoneEn_" + sIdx).c_str(), defaultEn[i] ? 1 : 0) != 0;
        cfg.zonePreset[i]  = std::clamp(ri(L"ScreenBorder", (L"ZonePr_" + sIdx).c_str(), defaultPr[i]), 0, WP_COUNT - 1);
    }

    cfg.bossAutoMute  = ri(L"BossKey", L"AutoMute", 1) != 0;
    cfg.bossAutoPause = ri(L"BossKey", L"AutoPause", 1) != 0;

    cfg.bossPresets.clear();
    int bCount = std::clamp(ri(L"BossPresets", L"Count", 0), 0, 64);
    for (int i = 0; i < bCount; ++i) {
        std::wstring idx = std::to_wstring(i);
        BossPreset bp;
        bp.enabled         = ri(L"BossPresets", (L"En_" + idx).c_str(), 1) != 0;
        bp.exeName         = ToLower(Trim(rs(L"BossPresets", (L"Exe_" + idx).c_str(), L"")));
        bp.displayName     = Trim(rs(L"BossPresets", (L"Name_" + idx).c_str(), L""));
        bp.exePath         = Trim(rs(L"BossPresets", (L"Path_" + idx).c_str(), L""));
        bp.hideKeyVk       = ri(L"BossPresets", (L"HideVk_" + idx).c_str(), 0);
        bp.hideKeyMods     = ri(L"BossPresets", (L"HideMods_" + idx).c_str(), 0);
        bp.unhideKeyVk   = ri(L"BossPresets", (L"UnhideVk_" + idx).c_str(), 0);
        bp.unhideKeyMods = ri(L"BossPresets", (L"UnhideMods_" + idx).c_str(), 0);
        bp.numLockRule   = std::clamp(ri(L"BossPresets", (L"NumLock_" + idx).c_str(), NL_ANY), 0, 2);
        if (!bp.exeName.empty()) {
            if (bp.displayName.empty()) bp.displayName = PrettyExeName(bp.exeName);
            cfg.bossPresets.push_back(std::move(bp));
        }
    }

    cfg.phrases.clear();
    int pCount = ri(L"Phrases", L"Count", -1);
    if (pCount < 0) {
        // Default example phrase (OFF by default per user preference)
        cfg.phrases.push_back({false, L",,g", L"your gmail here"});
        cfg.phrases.push_back({true,  L",,date", L"{DATE}"});
        cfg.phrases.push_back({true,  L",,time", L"{TIME}"});
    } else {
        pCount = std::min(pCount, 64);
        for (int i = 0; i < pCount; ++i) {
            std::wstring idx = std::to_wstring(i);
            PhraseEntry e;
            e.enabled = ri(L"Phrases", (L"En_" + idx).c_str(), 1) != 0;
            e.input   = rs(L"Phrases", (L"In_" + idx).c_str(), L"");
            e.output  = rs(L"Phrases", (L"Out_" + idx).c_str(), L"");
            cfg.phrases.push_back(std::move(e));
        }
    }

    PublishHookConfig(cfg);
}

// =============================================================================
// CUSTOM VECTOR ICON & TASKBAR IDENTITY
// =============================================================================

static void DrawPowerHubLogo(ID2D1RenderTarget* rt, D2D1_RECT_F r) {
    float w = r.right - r.left, h = r.bottom - r.top;
    float s = std::min(w, h);
    float ox = r.left + (w - s) * 0.5f, oy = r.top + (h - s) * 0.5f;

    ID2D1SolidColorBrush* br = nullptr;
    if (FAILED(rt->CreateSolidColorBrush(ColorFromRGB(24, 28, 36), &br)) || !br) return;

    float pad = s * 0.04f, rad = s * 0.25f;
    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + pad, oy + pad, ox + s - pad, oy + s - pad), rad, rad), br);
    br->SetColor(ColorFromRGB(72, 82, 102, 0.72f));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + pad + 0.5f, oy + pad + 0.5f, ox + s - pad - 0.5f, oy + s - pad - 0.5f), rad, rad),
                             br, std::max(1.0f, s * 0.025f));

    float px1 = ox + s * 0.19f, px2 = ox + s * 0.81f, th = s * 0.25f, kr = th * 0.36f;
    float ty1 = oy + s * 0.20f, ty2 = oy + s * 0.55f;

    br->SetColor(ColorFromRGB(22, 198, 128));
    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(px1, ty1, px2, ty1 + th), th * 0.5f, th * 0.5f), br);
    br->SetColor(ColorFromRGB(255, 255, 255));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px2 - th * 0.5f, ty1 + th * 0.5f), kr, kr), br);

    D2D1_ROUNDED_RECT botPill = D2D1::RoundedRect(D2D1::RectF(px1, ty2, px2, ty2 + th), th * 0.5f, th * 0.5f);
    br->SetColor(ColorFromRGB(46, 54, 70));
    rt->FillRoundedRectangle(botPill, br);
    br->SetColor(ColorFromRGB(82, 94, 116));
    rt->DrawRoundedRectangle(botPill, br, std::max(1.0f, s * 0.022f));
    br->SetColor(ColorFromRGB(178, 190, 210));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px1 + th * 0.5f, ty2 + th * 0.5f), kr, kr), br);
    br->Release();
}

static HICON CreatePowerHubIcon(ID2D1Factory* factory, int size) {
    if (!factory || size <= 0) return nullptr;
    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);
    if (!memDC) return nullptr;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP colorBmp = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!colorBmp) { DeleteDC(memDC); return nullptr; }
    HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(memDC, colorBmp));

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    ID2D1DCRenderTarget* rt = nullptr;
    if (SUCCEEDED(factory->CreateDCRenderTarget(&props, &rt)) && rt) {
        RECT rc{0, 0, size, size};
        if (SUCCEEDED(rt->BindDC(memDC, &rc))) {
            rt->BeginDraw();
            rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt->Clear(D2D1::ColorF(0, 0, 0, 0));
            DrawPowerHubLogo(rt, D2D1::RectF(0, 0, static_cast<float>(size), static_cast<float>(size)));
            rt->EndDraw();
        }
        rt->Release();
    }

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);

    HBITMAP maskBmp = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii{TRUE, 0, 0, maskBmp, colorBmp};
    HICON hIcon = CreateIconIndirect(&ii);
    DeleteObject(maskBmp);
    DeleteObject(colorBmp);
    return hIcon;
}

static void SetStandaloneTaskbarAppId(HWND hwnd) {
    if (!hwnd) return;
    using FnGetPropStore = HRESULT(WINAPI*)(HWND, REFIID, void**);
    HMODULE hShell = GetModuleHandleW(L"shell32.dll");
    if (!hShell) return;
    auto pGetStore = reinterpret_cast<FnGetPropStore>(GetProcAddress(hShell, "SHGetPropertyStoreForWindow"));
    if (!pGetStore) return;

    IPropertyStore* pps = nullptr;
    if (SUCCEEDED(pGetStore(hwnd, __uuidof(IPropertyStore), reinterpret_cast<void**>(&pps))) && pps) {
        PROPERTYKEY pkeyId{};
        pkeyId.fmtid = {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
        pkeyId.pid = 5;
        PROPVARIANT pv{}; pv.vt = VT_LPWSTR; pv.pwszVal = const_cast<LPWSTR>(L"PowerHub.WinUI3.DesktopApp");
        pps->SetValue(pkeyId, pv);

        PROPERTYKEY pkeyName = pkeyId; pkeyName.pid = 4;
        PROPVARIANT pvName{}; pvName.vt = VT_LPWSTR; pvName.pwszVal = const_cast<LPWSTR>(L"PowerHub");
        pps->SetValue(pkeyName, pvName);
        pps->Commit();
        pps->Release();
    }
}

// =============================================================================
// OFFICIAL WINDOWS 11 SETTINGS PALETTE (Refined Fluent 2 tones)
// =============================================================================

struct WinUI3Palette {
    bool dark = false;
    bool useSolidFallback = false;

    D2D1_COLOR_F windowBg{};
    D2D1_COLOR_F divider{};
    D2D1_COLOR_F cardBg{};
    D2D1_COLOR_F cardBgHover{};
    D2D1_COLOR_F cardBorder{};
    D2D1_COLOR_F cardTopEdge{};

    D2D1_COLOR_F ctrlBg{};
    D2D1_COLOR_F ctrlHover{};
    D2D1_COLOR_F ctrlPressed{};
    D2D1_COLOR_F ctrlBorder{};
    D2D1_COLOR_F ctrlBevel{};

    D2D1_COLOR_F textPrimary{};
    D2D1_COLOR_F textSecondary{};
    D2D1_COLOR_F textMuted{};

    D2D1_COLOR_F accent{};
    D2D1_COLOR_F accentHover{};
    D2D1_COLOR_F accentPressed{};
    D2D1_COLOR_F accentText{};

    D2D1_COLOR_F navSelected{};
    D2D1_COLOR_F navSelectedHover{};
    D2D1_COLOR_F navHover{};
    D2D1_COLOR_F navPressed{};

    D2D1_COLOR_F greenBg{};
    D2D1_COLOR_F greenText{};
    D2D1_COLOR_F amberBg{};
    D2D1_COLOR_F amberText{};
    D2D1_COLOR_F dangerHover{};
    D2D1_COLOR_F dangerText{};

    D2D1_COLOR_F popupBg{};
    D2D1_COLOR_F popupBorder{};
    D2D1_COLOR_F monitorFrameBg{};
    D2D1_COLOR_F gridCellSelected{};
    D2D1_COLOR_F gridCellHover{};
    D2D1_COLOR_F gridLine{};
    D2D1_COLOR_F scrollThumb{};
    D2D1_COLOR_F scrollThumbHover{};

    COLORREF editBgRef   = RGB(255, 255, 255);
    COLORREF editTextRef = RGB(24, 24, 24);
};

static WinUI3Palette BuildPalette(int themeMode) {
    bool dark = (themeMode == THEME_DARK) || (themeMode == THEME_AUTO && IsSystemDarkMode());
    bool win11 = IsWindows11OrNewer();
    WinUI3Palette p;
    p.dark = dark;
    p.useSolidFallback = !win11;
    D2D1_COLOR_F acc = ColorFromCOLORREF(GetWindowsAccentColor());

    if (dark) {
        // Refined calm Windows 11 Dark accent (#4CC2FF / lightened system accent)
        p.accent        = Lighten(acc, 0.30f);
        p.accentHover   = Lighten(acc, 0.40f);
        p.accentPressed = Lighten(acc, 0.20f);
        p.accentText    = ColorFromRGB(12, 12, 12);

        p.windowBg         = win11 ? ColorFromRGB(0, 0, 0, 0.0f) : ColorFromRGB(32, 32, 32);
        p.divider          = ColorFromRGB(255, 255, 255, 0.07f);
        p.cardBg           = ColorFromRGB(255, 255, 255, 0.048f);
        p.cardBgHover      = ColorFromRGB(255, 255, 255, 0.074f);
        p.cardBorder       = ColorFromRGB(0, 0, 0, 0.22f);
        p.cardTopEdge      = ColorFromRGB(255, 255, 255, 0.068f);
        p.ctrlBg           = ColorFromRGB(255, 255, 255, 0.056f);
        p.ctrlHover        = ColorFromRGB(255, 255, 255, 0.088f);
        p.ctrlPressed      = ColorFromRGB(255, 255, 255, 0.036f);
        p.ctrlBorder       = ColorFromRGB(255, 255, 255, 0.078f);
        p.ctrlBevel        = ColorFromRGB(255, 255, 255, 0.135f);
        p.textPrimary      = ColorFromRGB(246, 246, 246);
        p.textSecondary    = ColorFromRGB(200, 200, 200);
        p.textMuted        = ColorFromRGB(152, 152, 152);
        p.navSelected      = ColorFromRGB(255, 255, 255, 0.060f);
        p.navSelectedHover = ColorFromRGB(255, 255, 255, 0.082f);
        p.navHover         = ColorFromRGB(255, 255, 255, 0.050f);
        p.navPressed       = ColorFromRGB(255, 255, 255, 0.034f);
        p.greenBg          = ColorFromRGB(22, 198, 128, 0.16f);
        p.greenText        = ColorFromRGB(108, 203, 95);
        p.amberBg          = ColorFromRGB(252, 225, 0, 0.15f);
        p.amberText        = ColorFromRGB(252, 225, 0);
        p.dangerHover      = ColorFromRGB(196, 43, 28, 0.18f);
        p.dangerText       = ColorFromRGB(255, 153, 164);
        p.popupBg          = ColorFromRGB(44, 44, 44, 0.99f);
        p.popupBorder      = ColorFromRGB(255, 255, 255, 0.10f);
        p.monitorFrameBg   = ColorFromRGB(0, 0, 0, 0.22f);
        p.gridCellSelected = WithAlpha(p.accent, 0.20f);
        p.gridCellHover    = ColorFromRGB(255, 255, 255, 0.052f);
        p.gridLine         = ColorFromRGB(255, 255, 255, 0.075f);
        p.scrollThumb      = ColorFromRGB(255, 255, 255, 0.36f);
        p.scrollThumbHover = ColorFromRGB(255, 255, 255, 0.56f);
        p.editBgRef        = RGB(30, 30, 30);
        p.editTextRef      = RGB(246, 246, 246);
    } else {
        p.accent        = Darken(acc, 0.06f);
        p.accentHover   = Darken(acc, 0.14f);
        p.accentPressed = Darken(acc, 0.22f);
        p.accentText    = ColorFromRGB(255, 255, 255);

        p.windowBg         = win11 ? ColorFromRGB(0, 0, 0, 0.0f) : ColorFromRGB(243, 243, 243);
        p.divider          = ColorFromRGB(0, 0, 0, 0.06f);
        p.cardBg           = ColorFromRGB(255, 255, 255, 0.72f);
        p.cardBgHover      = ColorFromRGB(255, 255, 255, 0.92f);
        p.cardBorder       = ColorFromRGB(0, 0, 0, 0.065f);
        p.cardTopEdge      = ColorFromRGB(255, 255, 255, 0.92f);
        p.ctrlBg           = ColorFromRGB(255, 255, 255, 0.78f);
        p.ctrlHover        = ColorFromRGB(249, 249, 249, 0.96f);
        p.ctrlPressed      = ColorFromRGB(242, 242, 242, 0.85f);
        p.ctrlBorder       = ColorFromRGB(0, 0, 0, 0.08f);
        p.ctrlBevel        = ColorFromRGB(0, 0, 0, 0.16f);
        p.textPrimary      = ColorFromRGB(26, 26, 26);
        p.textSecondary    = ColorFromRGB(92, 92, 92);
        p.textMuted        = ColorFromRGB(122, 122, 122);
        p.navSelected      = ColorFromRGB(0, 0, 0, 0.048f);
        p.navSelectedHover = ColorFromRGB(0, 0, 0, 0.066f);
        p.navHover         = ColorFromRGB(0, 0, 0, 0.036f);
        p.navPressed       = ColorFromRGB(0, 0, 0, 0.024f);
        p.greenBg          = ColorFromRGB(223, 246, 221, 1.0f);
        p.greenText        = ColorFromRGB(15, 123, 15);
        p.amberBg          = ColorFromRGB(255, 244, 206, 1.0f);
        p.amberText        = ColorFromRGB(157, 93, 0);
        p.dangerHover      = ColorFromRGB(196, 43, 28, 0.10f);
        p.dangerText       = ColorFromRGB(196, 43, 28);
        p.popupBg          = ColorFromRGB(252, 252, 252, 0.99f);
        p.popupBorder      = ColorFromRGB(0, 0, 0, 0.09f);
        p.monitorFrameBg   = ColorFromRGB(0, 0, 0, 0.03f);
        p.gridCellSelected = WithAlpha(p.accent, 0.14f);
        p.gridCellHover    = ColorFromRGB(0, 0, 0, 0.038f);
        p.gridLine         = ColorFromRGB(0, 0, 0, 0.085f);
        p.scrollThumb      = ColorFromRGB(0, 0, 0, 0.34f);
        p.scrollThumbHover = ColorFromRGB(0, 0, 0, 0.54f);
        p.editBgRef        = RGB(255, 255, 255);
        p.editTextRef      = RGB(26, 26, 26);
    }
    return p;
}

// =============================================================================
// D2D DOUBLE-BUFFERED SURFACE
// =============================================================================

struct D2DSurface {
    HDC memDC = nullptr;
    HBITMAP dib = nullptr;
    HBITMAP oldBmp = nullptr;
    ID2D1DCRenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    int width = 0, height = 0;
    float surfaceDpi = 96.0f;
    UINT64 generation = 0; // incremented on recreate so cached ID2D1Bitmaps re-upload

    void Release() {
        SafeRelease(brush);
        SafeRelease(rt);
        if (memDC && oldBmp) { SelectObject(memDC, oldBmp); oldBmp = nullptr; }
        if (dib) { DeleteObject(dib); dib = nullptr; }
        if (memDC) { DeleteDC(memDC); memDC = nullptr; }
        width = height = 0;
    }

    bool Ensure(ID2D1Factory* factory, int w, int h, float dpi) {
        if (w <= 0 || h <= 0 || !factory) return false;
        if (rt && w == width && h == height && std::fabs(dpi - surfaceDpi) < 0.1f) return true;
        Release();

        HDC screenDC = GetDC(nullptr);
        memDC = CreateCompatibleDC(screenDC);
        ReleaseDC(nullptr, screenDC);
        if (!memDC) return false;

        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        dib = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dib) { Release(); return false; }
        oldBmp = static_cast<HBITMAP>(SelectObject(memDC, dib));

        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            dpi, dpi);
        if (FAILED(factory->CreateDCRenderTarget(&props, &rt))) { Release(); return false; }
        RECT rc{0, 0, w, h};
        if (FAILED(rt->BindDC(memDC, &rc))) { Release(); return false; }
        if (FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush))) { Release(); return false; }

        width = w; height = h; surfaceDpi = dpi; ++generation;
        return true;
    }
};

// =============================================================================
// MAIN APPLICATION ENGINE
// =============================================================================

class PowerHubApp {
public:
    static constexpr float kDefaultW = 960.0f;
    static constexpr float kDefaultH = 600.0f;
    static constexpr float kMinW     = 860.0f;
    static constexpr float kMinH     = 520.0f;
    static constexpr float kSidebarW = 236.0f;
    static constexpr float kToastW   = 264.0f;
    static constexpr float kToastH   = 42.0f;

    ID2D1Factory* d2dFactory = nullptr;
    IDWriteFactory* dwFactory = nullptr;
    IDWriteRenderingParams* dwParams = nullptr;

    IDWriteTextFormat* tfTitle       = nullptr;
    IDWriteTextFormat* tfSection     = nullptr;
    IDWriteTextFormat* tfBody        = nullptr;
    IDWriteTextFormat* tfBodyMed     = nullptr;
    IDWriteTextFormat* tfSmall       = nullptr;
    IDWriteTextFormat* tfSmallWrap   = nullptr;
    IDWriteTextFormat* tfSmallCenter = nullptr;
    IDWriteTextFormat* tfBadge       = nullptr;
    IDWriteTextFormat* tfBtn         = nullptr;
    IDWriteTextFormat* tfIcon        = nullptr;
    IDWriteTextFormat* tfIconSm      = nullptr;
    IDWriteTextFormat* tfIconLg      = nullptr;
    IDWriteTextFormat* tfToast       = nullptr;

    D2DSurface hubSurf;
    D2DSurface toastSurf;

    // Real App Icon Cache (CPU pixels + GPU/D2D bitmap tied to hubSurf.generation)
    struct CachedAppIcon {
        RawIconPixels raw;
        ID2D1Bitmap* bmp = nullptr;
        UINT64 gen = 0;
        bool tried = false;
    };
    std::unordered_map<std::wstring, CachedAppIcon> iconCache;

    HubConfig cfg;
    PageId activePage = PAGE_BORDER;
    int selectedZone  = ZONE_RIGHT_EDGE;
    UINT64 appliedModRev = 0;

    float dpi = 96.0f;
    int hoverId = CID_NONE, hoverAux = -1;
    int pressedId = CID_NONE, pressedAux = -1;
    int pressedDropdownIdx = -1;
    bool draggingSens = false;
    D2D1_RECT_F sensSliderRect{};
    WinUI3Palette cachedPal{};
    bool paletteValid = false;

    // Smooth inertial scrolling state per view
    float bossScroll = 0.0f,     bossScrollTarget = 0.0f;
    float pickerScroll = 0.0f,   pickerScrollTarget = 0.0f;
    float phraseScroll = 0.0f,   phraseScrollTarget = 0.0f;
    float settingsScroll = 0.0f, settingsScrollTarget = 0.0f;
    ScrollBarMetrics activeSB{};
    bool draggingSB = false;
    float sbDragGrabOffset = 0.0f;

    // Animations
    float navPillTop     = 78.0f;
    float navPillBot     = 94.0f;
    float pickerPillL    = 0.0f;  // animated sliding tab indicator (relative to tab rail left)
    float pickerPillR    = 0.0f;
    float pickerTabAnimT = 1.0f;  // subtle content slide when switching Active <-> Installed
    int   pickerTabDir   = 1;     // +1 = moving right (to Installed), -1 = moving left (to Active)
    float pageAnimT      = 1.0f;
    float dropdownAnimT  = 1.0f;
    std::map<long long, float> toggleAnim;
    std::map<long long, float> toggleTarget;
    std::map<long long, float> hoverAnim;
    LARGE_INTEGER animFreq{}, lastAnimTick{};
    bool animTimerRunning = false;
    bool trackingMouse = false;

    HICON hAppIconBig = nullptr;
    HICON hAppIconSmall = nullptr;

    std::vector<HitControl> controls;
    DropdownState dropdown;

    // Boss Key state
    BossViewMode bossView = BVM_MAIN;
    int bossPickerTab = 0;
    std::vector<AppCandidate> activeCandidates;
    std::vector<AppCandidate> installedCandidates;
    std::wstring appSearchQuery;
    bool installedScanned = false;
    int editingPresetIdx = -1;
    BossPreset draftPreset{};
    std::map<std::wstring, std::vector<HWND>> hiddenByExe;

    // Inline editing
    HWND hwndEdit = nullptr;
    WNDPROC origEditProc = nullptr;
    HFONT hEditFont = nullptr;
    HBRUSH hEditBrush = nullptr;
    D2D1_RECT_F editingRect{};
    int editingRowIdx = -1;
    int editingCol    = EDIT_NONE;

    std::map<HWND, OpacityState> winOpacityMap;

    std::wstring toastText, toastGlyph;
    HWND toastMonitorHwnd = nullptr;

    HHOOK kbHook = nullptr, mouseHook = nullptr;

    static PowerHubApp* s_inst;

    bool InitGraphics() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2dFactory)))
            return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(&dwFactory))))
            return false;

        // Official Windows 11 crisp, smooth text rendering params (no harsh stems!)
        dwFactory->CreateCustomRenderingParams(
            1.8f, 0.35f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT,
            DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, &dwParams);

        auto mkFmt = [&](PCWSTR font, float sz, DWRITE_FONT_WEIGHT w,
                         DWRITE_TEXT_ALIGNMENT ha, DWRITE_PARAGRAPH_ALIGNMENT va,
                         IDWriteTextFormat** out, bool wrap = false) {
            if (FAILED(dwFactory->CreateTextFormat(font, nullptr, w, DWRITE_FONT_STYLE_NORMAL,
                                                   DWRITE_FONT_STRETCH_NORMAL, sz, L"en-us", out)))
                return;
            (*out)->SetTextAlignment(ha);
            (*out)->SetParagraphAlignment(va);
            (*out)->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
            if (!wrap) {
                DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                IDWriteInlineObject* ellip = nullptr;
                if (SUCCEEDED(dwFactory->CreateEllipsisTrimmingSign(*out, &ellip))) {
                    (*out)->SetTrimming(&trim, ellip);
                    ellip->Release();
                }
            }
        };

        // Authentic Windows 11 Settings font weights: Regular & Medium (never chunky bold buttons!)
        mkFmt(L"Segoe UI Variable Display", 28.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfTitle);
        mkFmt(L"Segoe UI Variable Text",    14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfSection);
        mkFmt(L"Segoe UI Variable Text",    14.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfBody);
        mkFmt(L"Segoe UI Variable Text",    14.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfBodyMed);
        mkFmt(L"Segoe UI Variable Text",    12.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfSmall);
        mkFmt(L"Segoe UI Variable Text",    12.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,   &tfSmallWrap, true);
        mkFmt(L"Segoe UI Variable Text",    12.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfSmallCenter);
        mkFmt(L"Segoe UI Variable Text",    11.5f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfBadge);
        mkFmt(L"Segoe UI Variable Text",    13.5f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfBtn);
        mkFmt(L"Segoe Fluent Icons",        16.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfIcon);
        mkFmt(L"Segoe Fluent Icons",        13.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfIconSm);
        mkFmt(L"Segoe Fluent Icons",        24.0f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_CENTER,  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfIconLg);
        mkFmt(L"Segoe UI Variable Text",    13.0f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, &tfToast);

        return tfTitle && tfBody && tfSmall && tfSmallCenter;
    }

    void ClearIconBitmaps() {
        for (auto& kv : iconCache) {
            SafeRelease(kv.second.bmp);
            kv.second.gen = 0;
        }
    }

    void Shutdown() {
        if (g_hwndHub && IsWindow(g_hwndHub)) KillTimer(g_hwndHub, kTimerAnim);
        if (g_hwndToast && IsWindow(g_hwndToast)) KillTimer(g_hwndToast, kTimerToast);
        CloseInlineEdit(false);
        RestoreAllHiddenWindows();

        if (kbHook)    { UnhookWindowsHookEx(kbHook); kbHook = nullptr; }
        if (mouseHook) { UnhookWindowsHookEx(mouseHook); mouseHook = nullptr; }

        ClearIconBitmaps();
        iconCache.clear();

        if (hAppIconBig)   { DestroyIcon(hAppIconBig);   hAppIconBig = nullptr; }
        if (hAppIconSmall) { DestroyIcon(hAppIconSmall); hAppIconSmall = nullptr; }
        if (hEditBrush)    { DeleteObject(hEditBrush);   hEditBrush = nullptr; }
        if (hEditFont)     { DeleteObject(hEditFont);    hEditFont = nullptr; }

        hubSurf.Release();
        toastSurf.Release();

        SafeRelease(dwParams);
        SafeRelease(tfTitle); SafeRelease(tfSection); SafeRelease(tfBody); SafeRelease(tfBodyMed);
        SafeRelease(tfSmall); SafeRelease(tfSmallWrap); SafeRelease(tfSmallCenter); SafeRelease(tfBadge);
        SafeRelease(tfBtn); SafeRelease(tfIcon); SafeRelease(tfIconSm); SafeRelease(tfIconLg);
        SafeRelease(tfToast);
        SafeRelease(dwFactory); SafeRelease(d2dFactory);
    }

    ID2D1Bitmap* GetAppIconBitmap(ID2D1RenderTarget* rt, UINT64 gen, const std::wstring& exeLower, const std::wstring& hintPath = L"") {
        if (!rt || exeLower.empty()) return nullptr;
        auto& entry = iconCache[exeLower];
        if (!entry.tried) {
            entry.tried = true;
            entry.raw = ExtractExeIconPixels(exeLower, hintPath);
        }
        if (!entry.raw.valid) return nullptr;
        if (!entry.bmp || entry.gen != gen) {
            SafeRelease(entry.bmp);
            D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0f, 96.0f);
            if (SUCCEEDED(rt->CreateBitmap(
                    D2D1::SizeU(entry.raw.width, entry.raw.height),
                    entry.raw.bgra.data(),
                    entry.raw.width * 4, bp, &entry.bmp))) {
                entry.gen = gen;
            }
        }
        return entry.bmp;
    }

    void RefreshPalette() {
        cachedPal = BuildPalette(cfg.themeMode);
        paletteValid = true;
        if (hEditBrush) {
            DeleteObject(hEditBrush);
            hEditBrush = CreateSolidBrush(cachedPal.editBgRef);
        }
    }

    const WinUI3Palette& GetPalette() {
        if (!paletteValid) RefreshPalette();
        return cachedPal;
    }

    void SyncWindhawkHotkeyIfUpdated() {
        ModSettings ms;
        { std::lock_guard<std::mutex> lock(g_modCfgMutex); ms = g_modCfg; }
        if (ms.revision != appliedModRev) {
            bool firstLoad = (appliedModRev == 0);
            appliedModRev = ms.revision;
            if (!firstLoad) {
                cfg.dashHotkeyVk = ms.dashHotkeyVk;
                cfg.dashHotkeyMods = ms.dashHotkeyMods;
                SaveConfig(cfg);
            }
        }
    }

    void ApplyDwmStyle(HWND hwnd, int kind = 0 /* 0=main, 1=toast */) {
        RefreshPalette();
        BOOL dark = cachedPal.dark ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, kDwmwaDarkMode, &dark, sizeof(dark));

        DWORD corner = kDwmCornerRound;
        DwmSetWindowAttribute(hwnd, kDwmwaCornerPref, &corner, sizeof(corner));

        if (kind == 0) {
            DWORD border = kDwmColorDefault;
            DwmSetWindowAttribute(hwnd, kDwmwaBorderColor, &border, sizeof(border));
        }

        if (IsWindows11OrNewer()) {
            DWORD backdrop = (kind == 1)
                                 ? kDwmBackdropTrans
                                 : (SupportsMicaAlt() ? kDwmBackdropTab : kDwmBackdropMica);
            if (FAILED(DwmSetWindowAttribute(hwnd, kDwmwaBackdrop, &backdrop, sizeof(backdrop))) && kind == 0) {
                backdrop = kDwmBackdropMica;
                DwmSetWindowAttribute(hwnd, kDwmwaBackdrop, &backdrop, sizeof(backdrop));
            }
            MARGINS margins{-1, -1, -1, -1};
            DwmExtendFrameIntoClientArea(hwnd, &margins);
        }
    }

    void SyncHiddenMirror() {
        std::set<std::wstring> active;
        for (auto it = hiddenByExe.begin(); it != hiddenByExe.end(); ) {
            auto& vec = it->second;
            vec.erase(std::remove_if(vec.begin(), vec.end(),
                                     [](HWND h) { return !IsWindow(h); }),
                      vec.end());
            if (vec.empty()) it = hiddenByExe.erase(it);
            else { active.insert(it->first); ++it; }
        }
        std::lock_guard<std::mutex> lock(g_hiddenMirrorMutex);
        g_hiddenExeMirror = std::move(active);
    }

    float GetNavItemY(PageId p) const {
        int idx = 0;
        if (p == PAGE_BOSS) idx = 1;
        else if (p == PAGE_PHRASE) idx = 2;
        else if (p == PAGE_SETTINGS) idx = 3;
        return 74.0f + idx * 40.0f;
    }

    void GetClientDipSize(HWND hwnd, float& dipW, float& dipH) const {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        dipW = static_cast<float>(rc.right - rc.left) * 96.0f / dpi;
        dipH = static_cast<float>(rc.bottom - rc.top) * 96.0f / dpi;
    }

    void InvalidateDashboard() {
        if (g_hwndHub && IsWindow(g_hwndHub)) InvalidateRect(g_hwndHub, nullptr, FALSE);
    }

    void StartAnim() {
        if (!animTimerRunning && g_hwndHub && IsWindow(g_hwndHub)) {
            if (animFreq.QuadPart == 0) QueryPerformanceFrequency(&animFreq);
            QueryPerformanceCounter(&lastAnimTick);
            SetTimer(g_hwndHub, kTimerAnim, 8, nullptr);
            animTimerRunning = true;
        }
    }

    void TriggerPageTransition() { pageAnimT = 0.0f; StartAnim(); }

    // Scroll target helper
    float& CurrentScrollRef(int viewId) {
        if (viewId == 1) return bossScroll;
        if (viewId == 2) return pickerScroll;
        if (viewId == 3) return phraseScroll;
        return settingsScroll;
    }
    float& CurrentScrollTargetRef(int viewId) {
        if (viewId == 1) return bossScrollTarget;
        if (viewId == 2) return pickerScrollTarget;
        if (viewId == 3) return phraseScrollTarget;
        return settingsScrollTarget;
    }

    // -------------------------------------------------------------------------
    // BOSS KEY: APP SCAN, DUAL-MODE TOGGLE & FOCUS SWITCH
    // -------------------------------------------------------------------------

    void ScanActiveApps() {
        std::map<std::wstring, AppCandidate> found;
        EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
            auto* m = reinterpret_cast<std::map<std::wstring, AppCandidate>*>(lp);
            if (hwnd == g_hwndHub || hwnd == g_hwndToast) return TRUE;
            if (!IsWindowVisible(hwnd)) return TRUE;
            if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
            if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
            if (GetWindowTextLengthW(hwnd) == 0) return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            std::wstring full = GetProcessFullPath(pid);
            std::wstring exe = ExtractExeFromPath(full);
            if (!IsSystemIgnoredExe(exe) && m->find(exe) == m->end()) {
                (*m)[exe] = {exe, PrettyExeName(exe), full};
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&found));

        activeCandidates.clear();
        activeCandidates.reserve(found.size());
        for (auto& kv : found) activeCandidates.push_back(std::move(kv.second));
        std::sort(activeCandidates.begin(), activeCandidates.end(),
                  [](const AppCandidate& a, const AppCandidate& b) {
                      return ToLower(a.displayName) < ToLower(b.displayName);
                  });
    }

    std::vector<AppCandidate> GetFilteredCandidates() const {
        const auto& src = (bossPickerTab == 0) ? activeCandidates : installedCandidates;
        std::wstring q = ToLower(Trim(appSearchQuery));
        if (q.empty()) return src;
        std::vector<AppCandidate> out;
        for (const auto& item : src) {
            if (ToLower(item.displayName).find(q) != std::wstring::npos ||
                item.exeName.find(q) != std::wstring::npos) {
                out.push_back(item);
            }
        }
        return out;
    }

    void BrowseCustomExe() {
        wchar_t fileBuf[MAX_PATH] = {};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = g_hwndHub;
        ofn.lpstrFilter = L"Applications (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"Select Application (.exe)";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

        if (GetOpenFileNameW(&ofn)) {
            std::wstring full = CleanExeFullPath(fileBuf);
            std::wstring exe = ExtractExeFromPath(full);
            if (!exe.empty()) StartPresetConfig(exe, PrettyExeName(exe), full);
        }
    }

    void StartPresetConfig(const std::wstring& exeName, const std::wstring& displayName, const std::wstring& exePath = L"") {
        CloseInlineEdit(true);
        editingPresetIdx = -1;
        for (size_t i = 0; i < cfg.bossPresets.size(); ++i) {
            if (cfg.bossPresets[i].exeName == exeName) {
                editingPresetIdx = static_cast<int>(i);
                draftPreset = cfg.bossPresets[i];
                if (draftPreset.exePath.empty() && !exePath.empty()) draftPreset.exePath = exePath;
                bossView = BVM_CONFIG_PRESET;
                TriggerPageTransition();
                InvalidateDashboard();
                return;
            }
        }
        draftPreset = BossPreset{};
        draftPreset.enabled = true;
        draftPreset.exeName = exeName;
        draftPreset.exePath = exePath;
        draftPreset.displayName = displayName.empty() ? PrettyExeName(exeName) : displayName;
        bossView = BVM_CONFIG_PRESET;
        TriggerPageTransition();
        InvalidateDashboard();
    }

    int CountTotalHiddenWindows() {
        SyncHiddenMirror();
        int n = 0;
        for (const auto& kv : hiddenByExe) n += static_cast<int>(kv.second.size());
        return n;
    }

    static bool MatchesBind(int boundVk, int boundMods, int vk, int mods) {
        if (boundVk == 0 || boundVk != vk) return false;
        if (IsMouseBindVk(vk)) return true;
        return boundMods == mods;
    }

    static bool NumLockAllows(int rule, bool numLockOn) {
        return rule == NL_ANY || (rule == NL_REQUIRE_OFF && !numLockOn) || (rule == NL_REQUIRE_ON && numLockOn);
    }

    void HandleBossKeyEvent(int vk, int mods) {
        if (vk == 0) return;
        SyncHiddenMirror();

        bool numLockOn = (GetKeyState(VK_NUMLOCK) & 1) != 0;
        std::set<std::wstring> exesToHide, exesToUnhide;

        for (const auto& p : cfg.bossPresets) {
            if (!p.enabled) continue;
            bool hasHidden = hiddenByExe.count(p.exeName) > 0;
            bool matchHide   = MatchesBind(p.hideKeyVk, p.hideKeyMods, vk, mods);
            bool matchUnhide = MatchesBind(p.unhideKeyVk, p.unhideKeyMods, vk, mods);

            if (matchHide && matchUnhide) {
                if (hasHidden) {
                    if (NumLockAllows(p.numLockRule, numLockOn)) exesToUnhide.insert(p.exeName);
                } else {
                    exesToHide.insert(p.exeName);
                }
            } else {
                if (matchHide) exesToHide.insert(p.exeName);
                if (matchUnhide && hasHidden && NumLockAllows(p.numLockRule, numLockOn)) {
                    exesToUnhide.insert(p.exeName);
                }
            }
        }

        if (!exesToHide.empty()) {
            struct HCtx {
                const std::set<std::wstring>* targets;
                std::vector<std::pair<std::wstring, HWND>> found;
            } ctx{&exesToHide, {}};

            EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
                auto* c = reinterpret_cast<HCtx*>(lp);
                if (hwnd == g_hwndHub || hwnd == g_hwndToast) return TRUE;
                if (!IsWindowVisible(hwnd)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                std::wstring exe = GetProcessExeName(pid);
                if (c->targets->count(exe)) {
                    c->found.push_back({exe, hwnd});
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&ctx));

            if (!ctx.found.empty()) {
                if (cfg.bossAutoPause) SendKeyCombo({VK_MEDIA_PLAY_PAUSE});
                if (cfg.bossAutoMute)  SetSystemMute(true, false);

                for (auto& pair : ctx.found) {
                    ShowWindow(pair.second, SW_HIDE);
                    auto& vec = hiddenByExe[pair.first];
                    if (std::find(vec.begin(), vec.end(), pair.second) == vec.end()) {
                        vec.push_back(pair.second);
                    }
                }
                SyncHiddenMirror();
                InvalidateDashboard();
            }
        }

        if (!exesToUnhide.empty()) {
            HWND lastValid = nullptr;
            bool anyRestored = false;
            for (const auto& exe : exesToUnhide) {
                auto it = hiddenByExe.find(exe);
                if (it == hiddenByExe.end()) continue;
                for (HWND h : it->second) {
                    if (IsWindow(h)) {
                        ShowWindow(h, SW_SHOW);
                        lastValid = h;
                        anyRestored = true;
                    }
                }
                hiddenByExe.erase(it);
            }
            if (anyRestored) {
                SyncHiddenMirror();
                if (cfg.bossAutoMute && hiddenByExe.empty()) SetSystemMute(false, false);
                if (lastValid) SetForegroundWindow(lastValid);
                InvalidateDashboard();
            }
        }
    }

    void RestoreAllHiddenWindows() {
        HWND lastValid = nullptr;
        bool any = false;
        for (auto& kv : hiddenByExe) {
            for (HWND h : kv.second) {
                if (IsWindow(h)) {
                    ShowWindow(h, SW_SHOW);
                    lastValid = h;
                    any = true;
                }
            }
        }
        hiddenByExe.clear();
        SyncHiddenMirror();
        if (any) {
            if (cfg.bossAutoMute) SetSystemMute(false, false);
            if (lastValid) SetForegroundWindow(lastValid);
            InvalidateDashboard();
        }
    }

    // -------------------------------------------------------------------------
    // SCREEN BORDER, OPACITY, PIN, PHRASE
    // -------------------------------------------------------------------------

    void ExecuteEdgeWheel(int zone, bool wheelUp) {
        if (zone < 0 || zone >= ZONE_COUNT || !cfg.zoneEnabled[zone]) return;
        switch (cfg.zonePreset[zone]) {
            case WP_VOLUME: AdjustSystemVolume(wheelUp ? 0.02f : -0.02f); break;
            case WP_MEDIA:  SendKeyCombo({static_cast<WORD>(wheelUp ? VK_MEDIA_PREV_TRACK : VK_MEDIA_NEXT_TRACK)}); break;
            case WP_TAB:    if (wheelUp) SendKeyCombo({VK_CONTROL, VK_SHIFT, VK_TAB}); else SendKeyCombo({VK_CONTROL, VK_TAB}); break;
            case WP_SWITCH_WIN: {
                static ULONGLONG lastTick = 0;
                ULONGLONG now = GetTickCount64();
                if (now - lastTick < 150) break;
                lastTick = now;
                if (wheelUp) SendKeyCombo({VK_SPACE});
                else         SendKeyCombo({VK_MENU, VK_TAB});
                break;
            }
            case WP_VDESKTOP: if (wheelUp) SendKeyCombo({VK_LWIN, VK_CONTROL, VK_LEFT}); else SendKeyCombo({VK_LWIN, VK_CONTROL, VK_RIGHT}); break;
            case WP_PAGE:     SendKeyCombo({static_cast<WORD>(wheelUp ? VK_PRIOR : VK_NEXT)}); break;
            case WP_HOME_END: SendKeyCombo({static_cast<WORD>(wheelUp ? VK_HOME : VK_END)}); break;
            default: break;
        }
    }

    void ExecuteTaskbarMiddleClick() {
        switch (cfg.taskbarMidAction) {
            case TM_MUTE:     SetSystemMute(false, true); break;
            case TM_TASKVIEW: SendKeyCombo({VK_LWIN, VK_TAB}); break;
            case TM_CUSTOM: {
                if (cfg.taskbarCustomVk == 0) break;
                std::vector<WORD> keys;
                if (cfg.taskbarCustomMods & kModCtrl)  keys.push_back(VK_CONTROL);
                if (cfg.taskbarCustomMods & kModAlt)   keys.push_back(VK_MENU);
                if (cfg.taskbarCustomMods & kModShift) keys.push_back(VK_SHIFT);
                if (cfg.taskbarCustomMods & kModWin)   keys.push_back(VK_LWIN);
                keys.push_back(static_cast<WORD>(cfg.taskbarCustomVk));
                SendKeyCombo(keys);
                break;
            }
            default: break;
        }
    }

    void StepWindowOpacity(HWND hwnd, int deltaPct) {
        if (!hwnd || !IsWindow(hwnd) || hwnd == g_hwndHub || hwnd == g_hwndToast) return;
        hwnd = GetAncestor(hwnd, GA_ROOT);
        if (!hwnd || hwnd == g_hwndHub || hwnd == g_hwndToast) return;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (IsSystemIgnoredExe(GetProcessExeName(pid))) return;

        OpacityState st{};
        auto it = winOpacityMap.find(hwnd);
        if (it != winOpacityMap.end()) {
            st = it->second;
        } else {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if (ex & WS_EX_LAYERED) {
                BYTE alpha = 255; DWORD flags = 0;
                if (GetLayeredWindowAttributes(hwnd, nullptr, &alpha, &flags) && (flags & LWA_ALPHA)) {
                    st.percent = static_cast<int>(std::round(alpha * 100.0f / 255.0f));
                }
            }
        }

        int next = std::clamp(st.percent + deltaPct, 5, 100);
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (next >= 100) {
            if (ex & WS_EX_LAYERED) {
                SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
                if (st.addedLayered) SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
            }
            winOpacityMap.erase(hwnd);
        } else {
            if (!(ex & WS_EX_LAYERED)) {
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
                st.addedLayered = true;
            }
            BYTE alpha = static_cast<BYTE>(std::clamp(static_cast<int>(std::round(next * 255.0f / 100.0f)), 13, 255));
            SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
            st.percent = next;
            winOpacityMap[hwnd] = st;
        }
        toastMonitorHwnd = hwnd;
        ShowToast(L"Window opacity  ·  " + std::to_wstring(next) + L"%", L"\xE7B3");
    }

    void ToggleAlwaysOnTop(HWND hwnd) {
        if (!hwnd || !IsWindow(hwnd) || hwnd == g_hwndHub || hwnd == g_hwndToast) return;
        hwnd = GetAncestor(hwnd, GA_ROOT);
        if (!hwnd || hwnd == g_hwndHub || hwnd == g_hwndToast) return;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        bool top = (ex & WS_EX_TOPMOST) != 0;
        SetWindowPos(hwnd, top ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        toastMonitorHwnd = hwnd;
        ShowToast(top ? L"Window unpinned" : L"Pinned always on top", top ? L"\xE77A" : L"\xE718");
    }

    void ExpandPendingPhrase(int idx) {
        if (idx < 0 || idx >= static_cast<int>(cfg.phrases.size())) return;
        const auto& p = cfg.phrases[idx];
        if (!p.enabled || p.input.empty()) return;
        SendBackspacesAndUnicode(p.input.size(), ExpandTokens(p.output));
    }

    void ShowToast(const std::wstring& msg, const std::wstring& glyph) {
        if (!cfg.showHudToasts || !g_hwndToast || !IsWindow(g_hwndToast)) return;
        toastText = msg; toastGlyph = glyph;
        HMONITOR hMon = (toastMonitorHwnd && IsWindow(toastMonitorHwnd))
                            ? MonitorFromWindow(toastMonitorHwnd, MONITOR_DEFAULTTONEAREST)
                            : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{}; mi.cbSize = sizeof(mi);
        GetMonitorInfoW(hMon, &mi);

        int pw = static_cast<int>(std::round(kToastW * dpi / 96.0f));
        int ph = static_cast<int>(std::round(kToastH * dpi / 96.0f));
        int px = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - pw) / 2;
        int py = mi.rcWork.bottom - ph - static_cast<int>(std::round(24.0f * dpi / 96.0f));

        ApplyDwmStyle(g_hwndToast, 1);
        SetWindowPos(g_hwndToast, HWND_TOPMOST, px, py, pw, ph, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(g_hwndToast, nullptr, FALSE);
        SetTimer(g_hwndToast, kTimerToast, 1450, nullptr);
    }

    void PaintToast(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left, h = rc.bottom - rc.top;
        if (w > 0 && h > 0 && toastSurf.Ensure(d2dFactory, w, h, dpi)) {
            const WinUI3Palette& pal = GetPalette();
            ID2D1DCRenderTarget* rt = toastSurf.rt;
            ID2D1SolidColorBrush* br = toastSurf.brush;
            rt->BeginDraw();
            rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            if (dwParams) rt->SetTextRenderingParams(dwParams);
            rt->Clear(pal.useSolidFallback ? pal.popupBg : WithAlpha(pal.popupBg, 0.74f));

            float dipW = w * 96.0f / dpi, dipH = h * 96.0f / dpi;
            br->SetColor(pal.popupBorder);
            rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, dipW - 0.5f, dipH - 0.5f), 8.0f, 8.0f), br, 1.0f);

            float textLeft = 16.0f;
            if (!toastGlyph.empty() && tfIconSm) {
                br->SetColor(pal.accent);
                rt->DrawTextW(toastGlyph.c_str(), static_cast<UINT32>(toastGlyph.size()), tfIconSm,
                              D2D1::RectF(14.0f, 0.0f, 36.0f, dipH), br);
                textLeft = 40.0f;
            }
            br->SetColor(pal.textPrimary);
            rt->DrawTextW(toastText.c_str(), static_cast<UINT32>(toastText.size()), tfToast,
                          D2D1::RectF(textLeft, 0.0f, dipW - 14.0f, dipH), br);

            if (rt->EndDraw() == D2DERR_RECREATE_TARGET) toastSurf.Release();
            else BitBlt(hdc, 0, 0, w, h, toastSurf.memDC, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
    }

    // -------------------------------------------------------------------------
    // INLINE EDIT BOX
    // -------------------------------------------------------------------------

    static LRESULT CALLBACK InlineEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        PowerHubApp* app = s_inst;
        if (msg == WM_KEYDOWN) {
            if (wp == VK_RETURN) { if (app) app->CloseInlineEdit(true); return 0; }
            if (wp == VK_ESCAPE) {
                if (app) {
                    if (app->editingCol == EDIT_APP_SEARCH) {
                        app->appSearchQuery.clear();
                        app->pickerScroll = app->pickerScrollTarget = 0.0f;
                    }
                    app->CloseInlineEdit(false);
                }
                return 0;
            }
        } else if (msg == WM_CHAR && (wp == L'\r' || wp == 0x1B)) {
            return 0;
        }
        WNDPROC orig = app ? app->origEditProc : nullptr;
        return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    void EnsureEditFont() {
        if (hEditFont) { DeleteObject(hEditFont); hEditFont = nullptr; }
        float s = dpi / 96.0f;
        hEditFont = CreateFontW(-static_cast<int>(std::round(13.5f * s)), 0, 0, 0, FW_NORMAL,
                                FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                                L"Segoe UI Variable Text");
    }

    void OpenInlineEdit(int rowIdx, int col, const D2D1_RECT_F& dipRect) {
        CloseInlineEdit(true);
        std::wstring val;
        if (col == EDIT_BOSS_NAME) val = draftPreset.displayName;
        else if (col == EDIT_APP_SEARCH) val = appSearchQuery;
        else {
            if (rowIdx < 0 || rowIdx >= static_cast<int>(cfg.phrases.size())) return;
            val = (col == EDIT_PHRASE_IN) ? cfg.phrases[rowIdx].input : cfg.phrases[rowIdx].output;
        }
        editingRowIdx = rowIdx; editingCol = col; editingRect = dipRect;

        float s = dpi / 96.0f;
        int padL = static_cast<int>(std::round((col == EDIT_APP_SEARCH ? 34.0f : 10.0f) * s));
        int padR = static_cast<int>(std::round((col == EDIT_APP_SEARCH ? 32.0f : 10.0f) * s));
        int boxH = static_cast<int>(std::round((dipRect.bottom - dipRect.top) * s));
        int editH = std::max(16, std::min(boxH - static_cast<int>(std::round(6.0f * s)), static_cast<int>(std::round(19.0f * s))));
        int x = static_cast<int>(std::round(dipRect.left * s)) + padL;
        int y = static_cast<int>(std::round(dipRect.top * s)) + (boxH - editH) / 2;
        int w = std::max(24, static_cast<int>(std::round((dipRect.right - dipRect.left) * s)) - padL - padR);

        if (!hEditFont) EnsureEditFont();
        const WinUI3Palette& pal = GetPalette();
        if (hEditBrush) { DeleteObject(hEditBrush); hEditBrush = nullptr; }
        hEditBrush = CreateSolidBrush(pal.editBgRef);

        hwndEdit = CreateWindowExW(
            0, L"EDIT", val.c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            x, y, w, editH, g_hwndHub, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditCtrlId)),
            GetModuleHandleW(nullptr), nullptr);
        if (hwndEdit) {
            origEditProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(hwndEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(InlineEditProc)));
            SendMessageW(hwndEdit, WM_SETFONT, reinterpret_cast<WPARAM>(hEditFont), TRUE);
            if (col == EDIT_APP_SEARCH)
                SendMessageW(hwndEdit, EM_SETSEL, static_cast<WPARAM>(val.size()), static_cast<LPARAM>(val.size()));
            else
                SendMessageW(hwndEdit, EM_SETSEL, 0, -1);
            SetFocus(hwndEdit);
            InvalidateDashboard();
        }
    }

    void CloseInlineEdit(bool commit) {
        if (!hwndEdit) return;
        HWND ed = hwndEdit;
        int col = editingCol, row = editingRowIdx;
        hwndEdit = nullptr; editingRowIdx = -1; editingCol = EDIT_NONE;

        if (commit) {
            wchar_t buf[1024] = {};
            GetWindowTextW(ed, buf, ARRAYSIZE(buf));
            if (col == EDIT_BOSS_NAME) {
                std::wstring nm = Trim(buf);
                if (!nm.empty()) draftPreset.displayName = nm;
            } else if (col == EDIT_APP_SEARCH) {
                appSearchQuery = buf;
            } else if (row >= 0 && row < static_cast<int>(cfg.phrases.size())) {
                if (col == EDIT_PHRASE_IN)       cfg.phrases[row].input = Trim(buf);
                else if (col == EDIT_PHRASE_OUT) cfg.phrases[row].output = buf;
                SaveConfig(cfg);
            }
        }
        if (origEditProc) {
            SetWindowLongPtrW(ed, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origEditProc));
            origEditProc = nullptr;
        }
        DestroyWindow(ed);
        InvalidateDashboard();
    }

    // -------------------------------------------------------------------------
    // DROPDOWN FLYOUT
    // -------------------------------------------------------------------------

    void OpenDropdown(int targetId, const D2D1_RECT_F& anchor,
                      const std::vector<std::wstring>& items, int selIdx, float dipH) {
        if (dropdown.open && dropdown.targetId == targetId) {
            dropdown.open = false;
            InvalidateDashboard();
            return;
        }
        dropdown.open = true;
        dropdown.targetId = targetId;
        dropdown.anchorRect = anchor;
        dropdown.items = items;
        dropdown.selectedIdx = std::clamp(selIdx, 0, std::max(0, static_cast<int>(items.size()) - 1));
        dropdown.hoverIdx = dropdown.selectedIdx;

        float itemH = 34.0f;
        float maxMenuH = std::min(dipH - 36.0f, 340.0f);
        float menuH = std::min(maxMenuH, items.size() * itemH + 8.0f);
        float top = anchor.top - (dropdown.selectedIdx * itemH + 4.0f);
        top = std::clamp(top, 10.0f, std::max(10.0f, dipH - 12.0f - menuH));
        dropdown.menuRect = D2D1::RectF(anchor.left - 4.0f, top, anchor.right + 4.0f, top + menuH);
        dropdownAnimT = 0.0f;
        StartAnim();
        InvalidateDashboard();
    }

    void ApplyDropdownSelection(int idx) {
        if (idx < 0 || idx >= static_cast<int>(dropdown.items.size())) return;
        int tid = dropdown.targetId;
        dropdown.open = false;

        if (tid == CID_ZONE_PRESET_DD) {
            cfg.zonePreset[selectedZone] = idx;
            cfg.zoneEnabled[selectedZone] = (idx != WP_OFF);
            SaveConfig(cfg);
        } else if (tid == CID_TASKBAR_MID_DD) {
            cfg.taskbarMidAction = idx;
            SaveConfig(cfg);
        } else if (tid == CID_BOSS_CFG_NUMLOCK_DD) {
            draftPreset.numLockRule = idx;
        } else if (tid == CID_SET_THEME_DD) {
            cfg.themeMode = idx;
            SaveConfig(cfg);
            if (g_hwndHub) ApplyDwmStyle(g_hwndHub, 0);
        }
        InvalidateDashboard();
    }

    // -------------------------------------------------------------------------
    // SMOOTH 120Hz ANIMATION & INERTIAL SCROLLING
    // -------------------------------------------------------------------------

    void StepAnim() {
        if (animFreq.QuadPart == 0) QueryPerformanceFrequency(&animFreq);
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        float dt = (lastAnimTick.QuadPart > 0)
                       ? static_cast<float>(static_cast<double>(now.QuadPart - lastAnimTick.QuadPart) /
                                            static_cast<double>(animFreq.QuadPart))
                       : 0.016f;
        lastAnimTick = now;
        dt = std::clamp(dt, 0.001f, 0.05f);

        bool needMore = false;
        auto stepExp = [&](float& cur, float tgt, float speed) {
            float d = tgt - cur;
            if (std::fabs(d) > 0.25f) {
                cur += d * (1.0f - std::exp(-dt * speed));
                needMore = true;
            } else {
                cur = tgt;
            }
        };

        // Windows 11 silky smooth inertial scrolling!
        const float scrollSpeed = draggingSB ? 42.0f : 18.0f;
        stepExp(bossScroll,     bossScrollTarget,     scrollSpeed);
        stepExp(pickerScroll,   pickerScrollTarget,   scrollSpeed);
        stepExp(phraseScroll,   phraseScrollTarget,   scrollSpeed);
        stepExp(settingsScroll, settingsScrollTarget, scrollSpeed);

        // Connected NavigationView indicator
        float targetNavY = GetNavItemY(activePage);
        bool navPrs = (!dropdown.open && pressedId == CID_NAV_TAB && pressedAux == static_cast<int>(activePage));
        float targetTop = targetNavY + (navPrs ? 12.0f : 10.0f);
        float targetBot = targetNavY + (navPrs ? 24.0f : 26.0f);
        bool movingDown = (targetTop > navPillTop + 0.25f) || (targetBot > navPillBot + 0.25f);
        bool movingUp   = (targetTop < navPillTop - 0.25f) || (targetBot < navPillBot - 0.25f);
        stepExp(navPillTop, targetTop, movingUp ? 30.0f : (movingDown ? 14.0f : 24.0f));
        stepExp(navPillBot, targetBot, movingDown ? 30.0f : (movingUp ? 14.0f : 24.0f));

        // Connected WinUI 3 SelectorBar tab indicator (Active Apps <-> Installed Apps)
        constexpr float kTabW = 132.0f;
        constexpr float kTabGap = 4.0f;
        float tgtTabBase = (bossPickerTab == 0) ? 3.0f : (3.0f + kTabW + kTabGap);
        float tgtTabL = tgtTabBase + 18.0f;
        float tgtTabR = tgtTabBase + kTabW - 18.0f;
        bool moveRight = (tgtTabL > pickerPillL + 0.25f) || (tgtTabR > pickerPillR + 0.25f);
        bool moveLeft  = (tgtTabL < pickerPillL - 0.25f) || (tgtTabR < pickerPillR - 0.25f);
        if (pickerPillR <= pickerPillL) {
            pickerPillL = tgtTabL;
            pickerPillR = tgtTabR;
        } else {
            // Leading edge darts ahead, trailing edge catches up (authentic Fluent stretch & glide)
            stepExp(pickerPillL, tgtTabL, moveLeft  ? 32.0f : (moveRight ? 13.0f : 24.0f));
            stepExp(pickerPillR, tgtTabR, moveRight ? 32.0f : (moveLeft  ? 13.0f : 24.0f));
        }

        if (pickerTabAnimT < 1.0f) { pickerTabAnimT = std::min(1.0f, pickerTabAnimT + dt / 0.165f); needMore = true; }
        if (pageAnimT < 1.0f) { pageAnimT = std::min(1.0f, pageAnimT + dt / 0.165f); needMore = true; }
        if (dropdown.open && dropdownAnimT < 1.0f) { dropdownAnimT = std::min(1.0f, dropdownAnimT + dt / 0.130f); needMore = true; }

        float togFactor = 1.0f - std::exp(-dt * 24.0f);
        for (auto& kv : toggleTarget) {
            float& cur = toggleAnim[kv.first];
            float diff = kv.second - cur;
            if (std::fabs(diff) > 0.004f) { cur += diff * togFactor; needMore = true; }
            else cur = kv.second;
        }

        long long activeHovKey = -1;
        if (dropdown.open) {
            if (dropdown.hoverIdx >= 0) activeHovKey = MakeCtrlKey(CID_DD_ITEM, dropdown.hoverIdx);
        } else if (hoverId != CID_NONE) {
            activeHovKey = MakeCtrlKey(hoverId, hoverAux);
        }
        if (activeHovKey != -1 && hoverAnim.find(activeHovKey) == hoverAnim.end()) hoverAnim[activeHovKey] = 0.0f;

        float inFactor  = 1.0f - std::exp(-dt * 30.0f);
        float outFactor = 1.0f - std::exp(-dt * 16.0f);
        for (auto it = hoverAnim.begin(); it != hoverAnim.end(); ) {
            float target = (it->first == activeHovKey) ? 1.0f : 0.0f;
            float diff = target - it->second;
            if (std::fabs(diff) > 0.004f) {
                it->second += diff * (target > 0.5f ? inFactor : outFactor);
                needMore = true;
                ++it;
            } else if (target == 0.0f) {
                it = hoverAnim.erase(it);
            } else {
                it->second = 1.0f;
                ++it;
            }
        }

        InvalidateDashboard();
        if (!needMore && animTimerRunning && g_hwndHub && IsWindow(g_hwndHub)) {
            KillTimer(g_hwndHub, kTimerAnim);
            animTimerRunning = false;
        }
    }

    void ToggleDashboard() {
        if (!g_hwndHub || !IsWindow(g_hwndHub)) return;
        static ULONGLONG lastTick = 0;
        ULONGLONG now = GetTickCount64();
        if (now - lastTick < 260) return;
        lastTick = now;

        if (IsWindowVisible(g_hwndHub) && !IsIconic(g_hwndHub)) {
            CloseInlineEdit(true);
            dropdown.open = false;
            g_capturingKey.store(false);
            ShowWindow(g_hwndHub, SW_HIDE);
        } else {
            BOOL cloak = TRUE;
            DwmSetWindowAttribute(g_hwndHub, kDwmwaCloak, &cloak, sizeof(cloak));
            ApplyDwmStyle(g_hwndHub, 0);
            if (IsIconic(g_hwndHub)) ShowWindow(g_hwndHub, SW_RESTORE);
            ShowWindow(g_hwndHub, SW_SHOW);
            RedrawWindow(g_hwndHub, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
            DwmFlush();
            cloak = FALSE;
            DwmSetWindowAttribute(g_hwndHub, kDwmwaCloak, &cloak, sizeof(cloak));
            SetForegroundWindow(g_hwndHub);
        }
    }

    // -------------------------------------------------------------------------
    // OFFICIAL WINDOWS 11 SETTINGS RENDERER (NO DOUBLE TITLE BAR!)
    // -------------------------------------------------------------------------

    void PaintDashboard(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left, h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0 || !hubSurf.Ensure(d2dFactory, w, h, dpi)) {
            EndPaint(hwnd, &ps);
            return;
        }

        const WinUI3Palette& pal = GetPalette();
        ID2D1DCRenderTarget* rt = hubSurf.rt;
        ID2D1SolidColorBrush* br = hubSurf.brush;
        float dipW = w * 96.0f / dpi, dipH = h * 96.0f / dpi;

        controls.clear();
        activeSB = ScrollBarMetrics{};

        rt->BeginDraw();
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        if (dwParams) rt->SetTextRenderingParams(dwParams);
        rt->Clear(pal.windowBg);

        auto setCol = [&](D2D1_COLOR_F c) { br->SetColor(c); };
        auto fillRR = [&](D2D1_RECT_F r, float rad, D2D1_COLOR_F c) {
            setCol(c);
            rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), br);
        };
        auto strokeRR = [&](D2D1_RECT_F r, float rad, D2D1_COLOR_F c, float sw = 1.0f) {
            setCol(c);
            D2D1_RECT_F hr = D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f);
            rt->DrawRoundedRectangle(D2D1::RoundedRect(hr, rad, rad), br, sw);
        };
        auto drawTxt = [&](const std::wstring& s, D2D1_RECT_F r, IDWriteTextFormat* tf, D2D1_COLOR_F c) {
            if (!tf) return;
            setCol(c);
            rt->DrawTextW(s.c_str(), static_cast<UINT32>(s.size()), tf, r, br);
        };
        auto drawCard = [&](D2D1_RECT_F r, bool hovered = false) {
            fillRR(r, 8.0f, hovered ? pal.cardBgHover : pal.cardBg);
            strokeRR(r, 8.0f, pal.cardBorder, 1.0f);
            setCol(pal.cardTopEdge);
            rt->DrawLine(D2D1::Point2F(r.left + 8.0f, r.top + 1.0f),
                         D2D1::Point2F(r.right - 8.0f, r.top + 1.0f), br, 1.0f);
        };
        auto isHov = [&](int id, int aux = -1) {
            return !dropdown.open && hoverId == id && (aux == -1 || hoverAux == aux);
        };
        auto getHovAmt = [&](int id, int aux = 0) -> float {
            auto it = hoverAnim.find(MakeCtrlKey(id, aux));
            return (it != hoverAnim.end()) ? it->second : (isHov(id, aux) ? 1.0f : 0.0f);
        };
        auto isPressed = [&](int id, int aux = -1) {
            return !dropdown.open && pressedId == id && (aux == -1 || pressedAux == aux);
        };

        // Draws real high-res app icon if available, else cleanly centered monogram badge!
        auto drawAppIcon = [&](D2D1_RECT_F r, const std::wstring& exeLower, const std::wstring& displayName, const std::wstring& hintPath = L"") {
            ID2D1Bitmap* bmp = GetAppIconBitmap(rt, hubSurf.generation, exeLower, hintPath);
            if (bmp) {
                rt->DrawBitmap(bmp, r, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            } else {
                float rad = (r.right - r.left) * 0.22f;
                fillRR(r, rad, GetAppBadgeColor(exeLower, pal.dark));
                std::wstring initial = displayName.empty()
                                           ? L"A"
                                           : std::wstring(1, static_cast<wchar_t>(towupper(displayName[0])));
                drawTxt(initial, r, tfSmallCenter, GetAppBadgeFg(exeLower, pal.dark));
            }
        };

        // Authentic WinUI 3 Toggle Switch
        auto drawToggle = [&](float x, float y, bool on, int cid, int aux = 0, bool showLabel = true) {
            if (showLabel) {
                drawTxt(on ? L"On" : L"Off", D2D1::RectF(x - 32.0f, y - 1.0f, x - 9.0f, y + 21.0f),
                        tfSmall, pal.textSecondary);
            }
            D2D1_RECT_F pill = D2D1::RectF(x, y, x + 40.0f, y + 20.0f);
            controls.push_back({pill, cid, aux});
            float hAmt = getHovAmt(cid, aux);

            long long key = MakeCtrlKey(cid, aux);
            float target = on ? 1.0f : 0.0f;
            toggleTarget[key] = target;
            auto it = toggleAnim.find(key);
            float t = (it == toggleAnim.end()) ? (toggleAnim[key] = target) : it->second;
            if (std::fabs(target - t) > 0.004f) StartAnim();

            D2D1_COLOR_F offBg = ColorLerp(pal.ctrlBg, pal.ctrlHover, hAmt);
            D2D1_COLOR_F onBg  = ColorLerp(pal.accent, pal.accentHover, hAmt);
            fillRR(pill, 10.0f, ColorLerp(offBg, onBg, t));
            if (t < 0.98f) {
                D2D1_COLOR_F bdr = pal.textSecondary;
                bdr.a *= 0.62f * (1.0f - t);
                strokeRR(pill, 10.0f, bdr, 1.0f);
            }
            bool prs = isPressed(cid, aux);
            float thumbX = x + 10.0f + t * 20.0f;
            float rx = prs ? 8.2f : (6.0f + hAmt * 0.7f);
            float ry = 6.0f + hAmt * 0.4f;
            setCol(ColorLerp(pal.textSecondary, pal.accentText, t));
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, y + 10.0f), rx, ry), br);
        };

        // Authentic WinUI 3 ComboBox (4px radius, subtle bottom bevel)
        auto drawCombo = [&](D2D1_RECT_F r, const std::wstring& val, int cid) {
            controls.push_back({r, cid, 0});
            float hAmt = getHovAmt(cid, 0);
            bool active = dropdown.open && dropdown.targetId == cid;
            fillRR(r, 4.0f, ColorLerp(pal.ctrlBg, pal.ctrlHover, hAmt));
            strokeRR(r, 4.0f, active ? pal.accent : pal.ctrlBorder, active ? 1.2f : 1.0f);
            if (!active) {
                setCol(pal.ctrlBevel);
                rt->DrawLine(D2D1::Point2F(r.left + 4.0f, r.bottom - 0.5f),
                             D2D1::Point2F(r.right - 4.0f, r.bottom - 0.5f), br, 1.0f);
            }
            drawTxt(val, D2D1::RectF(r.left + 11.0f, r.top, r.right - 28.0f, r.bottom), tfBtn, pal.textPrimary);
            drawTxt(L"\xE70D", D2D1::RectF(r.right - 25.0f, r.top, r.right - 5.0f, r.bottom), tfIconSm, pal.textSecondary);
        };

        // Authentic WinUI 3 Standard / Accent Button (4px radius, Regular 13.5px text, crisp bevel)
        auto drawBtn = [&](D2D1_RECT_F r, const std::wstring& label, int cid, bool accent = false, int aux = 0, bool enabled = true) {
            if (enabled) controls.push_back({r, cid, aux});
            float hAmt = enabled ? getHovAmt(cid, aux) : 0.0f;
            bool prs = enabled && isPressed(cid, aux);
            if (accent) {
                D2D1_COLOR_F bg = !enabled ? WithAlpha(pal.accent, 0.35f)
                                           : (prs ? pal.accentPressed : ColorLerp(pal.accent, pal.accentHover, hAmt));
                fillRR(r, 4.0f, bg);
                if (enabled && !prs) {
                    setCol(ColorFromRGB(255, 255, 255, pal.dark ? 0.14f : 0.24f));
                    rt->DrawLine(D2D1::Point2F(r.left + 4.0f, r.top + 0.5f),
                                 D2D1::Point2F(r.right - 4.0f, r.top + 0.5f), br, 1.0f);
                }
                drawTxt(label, r, tfBtn, enabled ? pal.accentText : WithAlpha(pal.accentText, 0.6f));
            } else {
                D2D1_COLOR_F bg = prs ? pal.ctrlPressed : ColorLerp(pal.ctrlBg, pal.ctrlHover, hAmt);
                fillRR(r, 4.0f, enabled ? bg : WithAlpha(pal.ctrlBg, 0.4f));
                strokeRR(r, 4.0f, prs ? pal.ctrlBevel : pal.ctrlBorder, 1.0f);
                if (enabled && !prs) {
                    setCol(pal.ctrlBevel);
                    rt->DrawLine(D2D1::Point2F(r.left + 4.0f, r.bottom - 0.5f),
                                 D2D1::Point2F(r.right - 4.0f, r.bottom - 0.5f), br, 1.0f);
                }
                drawTxt(label, r, tfBtn, enabled ? pal.textPrimary : pal.textMuted);
            }
        };

        // Clean SelectorBar tab button (used with animated sliding underline rail)
        auto drawTabBtn = [&](D2D1_RECT_F r, const std::wstring& label, int cid, bool selected) {
            controls.push_back({r, cid, 0});
            float hAmt = getHovAmt(cid, 0);
            bool prs = isPressed(cid, 0);
            if (selected) {
                fillRR(r, 4.0f, prs ? pal.navPressed : ColorLerp(pal.navSelected, pal.navSelectedHover, hAmt));
            } else if (prs) {
                fillRR(r, 4.0f, pal.navPressed);
            } else if (hAmt > 0.004f) {
                D2D1_COLOR_F hc = pal.navHover;
                hc.a *= hAmt;
                fillRR(r, 4.0f, hc);
            }
            D2D1_COLOR_F tc = selected ? pal.textPrimary : pal.textSecondary;
            if (prs) tc.a *= 0.80f;
            drawTxt(label, r, selected ? tfBodyMed : tfBody, tc);
        };

        // Authentic WinUI 3 TextBox
        auto drawWinUI3TextBox = [&](D2D1_RECT_F r, const std::wstring& txt, bool focused, float hAmt,
                                     bool placeholder = false, PCWSTR leftIcon = nullptr, PCWSTR rightIcon = nullptr) {
            if (focused) {
                fillRR(r, 4.0f, ColorFromCOLORREF(pal.editBgRef));
                strokeRR(r, 4.0f, pal.ctrlBorder, 1.0f);
                fillRR(D2D1::RectF(r.left + 1.0f, r.bottom - 2.0f, r.right - 1.0f, r.bottom), 1.0f, pal.accent);
            } else {
                fillRR(r, 4.0f, ColorLerp(pal.ctrlBg, pal.ctrlHover, hAmt));
                strokeRR(r, 4.0f, pal.ctrlBorder, 1.0f);
                setCol(pal.ctrlBevel);
                rt->DrawLine(D2D1::Point2F(r.left + 4.0f, r.bottom - 0.5f),
                             D2D1::Point2F(r.right - 4.0f, r.bottom - 0.5f), br, 1.0f);
            }
            if (leftIcon) {
                drawTxt(leftIcon, D2D1::RectF(r.left + 8.0f, r.top, r.left + 28.0f, r.bottom), tfIconSm, pal.textMuted);
            }
            if (!focused) {
                float lp = leftIcon ? 34.0f : 10.0f;
                float rp = rightIcon ? 28.0f : 10.0f;
                drawTxt(txt, D2D1::RectF(r.left + lp, r.top, r.right - rp, r.bottom),
                        tfBtn, placeholder ? pal.textMuted : pal.textPrimary);
            }
            if (rightIcon && !focused) {
                D2D1_COLOR_F ic = pal.textMuted;
                ic.a *= (0.55f + hAmt * 0.45f);
                drawTxt(rightIcon, D2D1::RectF(r.right - 26.0f, r.top, r.right - 6.0f, r.bottom), tfIconSm, ic);
            }
        };

        auto drawIconBtn = [&](D2D1_RECT_F r, PCWSTR glyph, int cid, int aux, bool danger = false) {
            controls.push_back({r, cid, aux});
            float hAmt = getHovAmt(cid, aux);
            if (hAmt > 0.004f) {
                D2D1_COLOR_F bg = danger ? pal.dangerHover : pal.ctrlHover;
                bg.a *= hAmt;
                fillRR(r, 4.0f, bg);
            }
            drawTxt(glyph, r, tfIconSm, ColorLerp(pal.textMuted, danger ? pal.dangerText : pal.textPrimary, hAmt));
        };

        auto drawChip = [&](D2D1_RECT_F r, const std::wstring& txt, D2D1_COLOR_F bg, D2D1_COLOR_F fg) {
            fillRR(r, 4.0f, bg);
            drawTxt(txt, r, tfBadge, fg);
        };

        // Interactive draggable WinUI 3 scrollbar (thin at rest, expands smoothly on hover/drag!)
        auto drawScrollBar = [&](int viewId, float rightX, float trackTop, float trackBot,
                                 float contentH, float viewH, float scrollPos) {
            float maxS = contentH - viewH;
            if (maxS <= 1.0f) return;
            float trackH = trackBot - trackTop;
            if (trackH < 24.0f) return;
            float thumbH = std::max(34.0f, trackH * (viewH / contentH));
            float tNorm = std::clamp(scrollPos / maxS, 0.0f, 1.0f);
            float thumbY = trackTop + tNorm * (trackH - thumbH);

            D2D1_RECT_F hitTrack = D2D1::RectF(rightX - 12.0f, trackTop, rightX, trackBot);
            D2D1_RECT_F hitThumb = D2D1::RectF(rightX - 12.0f, thumbY, rightX, thumbY + thumbH);
            activeSB = {true, viewId, hitTrack, hitThumb, maxS};

            controls.push_back({hitThumb, CID_SCROLLBAR_THUMB, viewId});
            controls.push_back({hitTrack, CID_SCROLLBAR_TRACK, viewId});

            bool active = draggingSB || isHov(CID_SCROLLBAR_THUMB, viewId) || isHov(CID_SCROLLBAR_TRACK, viewId);
            float thick = active ? 6.0f : 3.0f;
            float rightPad = 3.0f;
            D2D1_RECT_F vis = D2D1::RectF(rightX - rightPad - thick, thumbY, rightX - rightPad, thumbY + thumbH);
            fillRR(vis, thick * 0.5f, active ? pal.scrollThumbHover : pal.scrollThumb);
        };

        // =====================================================================
        // LEFT NAVIGATION RAIL (Clean Windows 11 Settings style)
        // =====================================================================
        D2D1_RECT_F brandRect = D2D1::RectF(12.0f, 10.0f, kSidebarW - 10.0f, 62.0f);
        controls.push_back({brandRect, CID_STATUS_PILL, 0});
        float brandHov = getHovAmt(CID_STATUS_PILL, 0);
        if (brandHov > 0.004f) {
            D2D1_COLOR_F bc = isPressed(CID_STATUS_PILL) ? pal.navPressed : pal.navHover;
            bc.a *= brandHov;
            fillRR(brandRect, 6.0f, bc);
        }
        DrawPowerHubLogo(rt, D2D1::RectF(brandRect.left + 8.0f, brandRect.top + 8.0f,
                                         brandRect.left + 44.0f, brandRect.top + 44.0f));
        drawTxt(L"PowerHub", D2D1::RectF(brandRect.left + 54.0f, brandRect.top + 7.0f,
                                         brandRect.right - 8.0f, brandRect.top + 27.0f),
                tfBodyMed, pal.textPrimary);
        setCol(cfg.paused ? pal.amberText : ColorFromRGB(22, 198, 128));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(brandRect.left + 58.5f, brandRect.top + 36.5f), 3.4f, 3.4f), br);
        drawTxt(cfg.paused ? L"Paused · click to resume" : L"Active · click to pause",
                D2D1::RectF(brandRect.left + 66.0f, brandRect.top + 26.0f, brandRect.right - 6.0f, brandRect.top + 45.0f),
                tfSmall, pal.textMuted);

        struct NavItem { PageId page; PCWSTR icon; PCWSTR label; D2D1_COLOR_F iconCol; };
        NavItem navs[] = {
            {PAGE_BORDER,   L"\xE740", L"Screen Border",  pal.dark ? ColorFromRGB(76, 194, 255)  : ColorFromRGB(0, 120, 212)},
            {PAGE_BOSS,     L"\xED1A", L"Boss Key",       pal.dark ? ColorFromRGB(72, 212, 146)  : ColorFromRGB(16, 137, 62)},
            {PAGE_PHRASE,   L"\xE8AC", L"Phrase Replace", pal.dark ? ColorFromRGB(255, 196, 62)  : ColorFromRGB(198, 114, 0)},
            {PAGE_SETTINGS, L"\xE713", L"Settings",       pal.dark ? ColorFromRGB(154, 196, 255) : ColorFromRGB(64, 108, 176)},
        };

        int hiddenCount = CountTotalHiddenWindows();
        float navY = 74.0f;
        for (int i = 0; i < 4; ++i) {
            D2D1_RECT_F nr = D2D1::RectF(12.0f, navY, kSidebarW - 10.0f, navY + 36.0f);
            controls.push_back({nr, CID_NAV_TAB, static_cast<int>(navs[i].page)});
            bool sel = (activePage == navs[i].page);
            bool prs = isPressed(CID_NAV_TAB, static_cast<int>(navs[i].page));
            float hAmt = getHovAmt(CID_NAV_TAB, static_cast<int>(navs[i].page));

            if (sel) fillRR(nr, 5.0f, prs ? pal.navPressed : ColorLerp(pal.navSelected, pal.navSelectedHover, hAmt));
            else if (prs) fillRR(nr, 5.0f, pal.navPressed);
            else if (hAmt > 0.004f) {
                D2D1_COLOR_F hc = pal.navHover; hc.a *= hAmt;
                fillRR(nr, 5.0f, hc);
            }

            D2D1_COLOR_F ic = navs[i].iconCol;
            D2D1_COLOR_F tc = pal.textPrimary;
            if (prs) { ic.a *= 0.78f; tc.a *= 0.78f; }
            drawTxt(navs[i].icon, D2D1::RectF(nr.left + 12.0f, nr.top, nr.left + 32.0f, nr.bottom), tfIconSm, ic);
            drawTxt(navs[i].label, D2D1::RectF(nr.left + 42.0f, nr.top, nr.right - 34.0f, nr.bottom),
                    sel ? tfBodyMed : tfBody, tc);

            if (navs[i].page == PAGE_BOSS && hiddenCount > 0) {
                drawChip(D2D1::RectF(nr.right - 28.0f, nr.top + 9.0f, nr.right - 8.0f, nr.bottom - 9.0f),
                         std::to_wstring(hiddenCount), pal.amberBg, pal.amberText);
            }
            navY += 40.0f;
        }

        fillRR(D2D1::RectF(12.0f, navPillTop, 15.0f, navPillBot), 1.5f, pal.accent);

        drawTxt(ShortcutToName(cfg.dashHotkeyMods, cfg.dashHotkeyVk),
                D2D1::RectF(20.0f, dipH - 30.0f, kSidebarW - 58.0f, dipH - 12.0f), tfSmall, pal.textMuted);
        drawTxt(kVersionStr,
                D2D1::RectF(kSidebarW - 60.0f, dipH - 30.0f, kSidebarW - 14.0f, dipH - 12.0f), tfSmall, pal.textMuted);

        // =====================================================================
        // CONTENT PANE
        // =====================================================================
        float contentPadX = 28.0f;
        float cw = std::min(dipW - kSidebarW - contentPadX * 2.0f, 920.0f);
        float cx = kSidebarW + contentPadX;
        float topY = 16.0f;

        float ease = 1.0f - std::pow(1.0f - pageAnimT, 3.0f);
        rt->PushAxisAlignedClip(D2D1::RectF(kSidebarW, 0.0f, dipW, dipH), D2D1_ANTIALIAS_MODE_ALIASED);
        rt->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, (1.0f - ease) * 8.0f));

        if (activePage == PAGE_BORDER) {
            float y = topY;
            drawTxt(L"Screen Border", D2D1::RectF(cx, y, cx + 320.0f, y + 36.0f), tfTitle, pal.textPrimary);
            drawChip(D2D1::RectF(cx + cw - (cfg.fpsSafeMode ? 98.0f : 78.0f), y + 8.0f, cx + cw, y + 30.0f),
                     cfg.fpsSafeMode ? L"FPS-Safe On" : L"Always On",
                     cfg.fpsSafeMode ? pal.greenBg : pal.ctrlBg,
                     cfg.fpsSafeMode ? pal.greenText : pal.textSecondary);
            y += 48.0f;

            float gridCardW = std::clamp(cw * 0.48f, 290.0f, 344.0f);
            float gridCardH = 316.0f;
            float gx = cx;
            drawCard(D2D1::RectF(gx, y, gx + gridCardW, y + gridCardH));

            float padG = 14.0f;
            float bezelW = gridCardW - padG * 2.0f, bezelH = gridCardH - padG * 2.0f;
            float bx = gx + padG, by = y + padG;
            fillRR(D2D1::RectF(bx, by, bx + bezelW, by + bezelH), 7.0f, pal.monitorFrameBg);

            float cellW = bezelW / 3.0f, cellH = bezelH / 3.0f;
            int gridMap[3][3] = {
                {ZONE_TOP_LEFT,  ZONE_TOP_EDGE,  ZONE_TOP_RIGHT},
                {ZONE_LEFT_EDGE, -1,             ZONE_RIGHT_EDGE},
                {ZONE_BOT_LEFT,  ZONE_BOT_EDGE,  ZONE_BOT_RIGHT}
            };
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 3; ++c) {
                    int zid = gridMap[r][c];
                    D2D1_RECT_F cr = D2D1::RectF(bx + c * cellW + 4.0f, by + r * cellH + 4.0f,
                                                 bx + (c + 1) * cellW - 4.0f, by + (r + 1) * cellH - 4.0f);
                    if (zid < 0) {
                        drawTxt(L"\xE7F4", D2D1::RectF(cr.left, cr.top + 8.0f, cr.right, cr.bottom - 18.0f),
                                tfIconLg, WithAlpha(pal.textMuted, 0.55f));
                        drawTxt(L"Display", D2D1::RectF(cr.left, cr.bottom - 28.0f, cr.right, cr.bottom - 8.0f),
                                tfSmallCenter, pal.textMuted);
                        continue;
                    }
                    controls.push_back({cr, CID_GRID_ZONE, zid});
                    bool sel = (selectedZone == zid);
                    bool act = cfg.zoneEnabled[zid] && cfg.zonePreset[zid] != WP_OFF;
                    float hAmt = getHovAmt(CID_GRID_ZONE, zid);
                    if (sel) { fillRR(cr, 6.0f, pal.gridCellSelected); strokeRR(cr, 6.0f, pal.accent, 1.3f); }
                    else if (act) { fillRR(cr, 6.0f, ColorLerp(pal.ctrlBg, pal.ctrlHover, hAmt)); strokeRR(cr, 6.0f, WithAlpha(pal.accent, 0.42f), 1.0f); }
                    else if (hAmt > 0.004f) { D2D1_COLOR_F gc = pal.gridCellHover; gc.a *= hAmt; fillRR(cr, 6.0f, gc); }

                    if (act) {
                        D2D1_COLOR_F strip = sel ? pal.accent : WithAlpha(pal.accent, 0.72f);
                        if (zid == ZONE_LEFT_EDGE)       fillRR(D2D1::RectF(cr.left + 2.0f, cr.top + 14.0f, cr.left + 5.0f, cr.bottom - 14.0f), 1.5f, strip);
                        else if (zid == ZONE_RIGHT_EDGE) fillRR(D2D1::RectF(cr.right - 5.0f, cr.top + 14.0f, cr.right - 2.0f, cr.bottom - 14.0f), 1.5f, strip);
                        else if (zid == ZONE_TOP_EDGE)   fillRR(D2D1::RectF(cr.left + 16.0f, cr.top + 2.0f, cr.right - 16.0f, cr.top + 5.0f), 1.5f, strip);
                        else if (zid == ZONE_BOT_EDGE)   fillRR(D2D1::RectF(cr.left + 16.0f, cr.bottom - 5.0f, cr.right - 16.0f, cr.bottom - 2.0f), 1.5f, strip);
                        else                             fillRR(D2D1::RectF(cr.left + 6.0f, cr.top + 6.0f, cr.left + 12.0f, cr.top + 12.0f), 3.0f, strip);
                    }
                    std::wstring lbl = act ? GetWheelPresetShort(cfg.zonePreset[zid]) : L"";
                    if (!lbl.empty()) drawTxt(lbl, D2D1::RectF(cr.left + 4.0f, cr.top + 4.0f, cr.right - 4.0f, cr.bottom - 4.0f),
                                              tfSmallCenter, sel ? pal.textPrimary : pal.textSecondary);
                }
            }
            setCol(pal.gridLine);
            for (int i = 1; i <= 2; ++i) {
                rt->DrawLine(D2D1::Point2F(bx + i * cellW, by + 6.0f), D2D1::Point2F(bx + i * cellW, by + bezelH - 6.0f), br, 1.0f);
                rt->DrawLine(D2D1::Point2F(bx + 6.0f, by + i * cellH), D2D1::Point2F(bx + bezelW - 6.0f, by + i * cellH), br, 1.0f);
            }

            float rx = gx + gridCardW + 14.0f, rw = (cx + cw) - rx;
            bool isCorner = (selectedZone == ZONE_TOP_LEFT || selectedZone == ZONE_TOP_RIGHT ||
                             selectedZone == ZONE_BOT_LEFT || selectedZone == ZONE_BOT_RIGHT);

            float ry = y;
            drawCard(D2D1::RectF(rx, ry, rx + rw, ry + 78.0f));
            drawTxt(GetZoneTitle(selectedZone), D2D1::RectF(rx + 20.0f, ry + 15.0f, rx + rw - 102.0f, ry + 41.0f), tfSection, pal.textPrimary);
            drawTxt(isCorner ? L"Tight 24 px corner trigger zone" : L"Full screen-side trigger zone",
                    D2D1::RectF(rx + 20.0f, ry + 43.0f, rx + rw - 102.0f, ry + 63.0f), tfSmall, pal.textMuted);
            drawToggle(rx + rw - 58.0f, ry + 29.0f, cfg.zoneEnabled[selectedZone], CID_ZONE_ENABLE);
            ry += 84.0f;

            drawCard(D2D1::RectF(rx, ry, rx + rw, ry + 118.0f));
            drawTxt(L"Scroll wheel action", D2D1::RectF(rx + 20.0f, ry + 14.0f, rx + rw - 20.0f, ry + 34.0f), tfBodyMed, pal.textPrimary);
            drawCombo(D2D1::RectF(rx + 20.0f, ry + 42.0f, rx + rw - 20.0f, ry + 76.0f),
                      GetWheelPresetName(cfg.zonePreset[selectedZone]), CID_ZONE_PRESET_DD);
            drawTxt(GetWheelPresetHint(cfg.zoneEnabled[selectedZone] ? cfg.zonePreset[selectedZone] : WP_OFF),
                    D2D1::RectF(rx + 20.0f, ry + 85.0f, rx + rw - 20.0f, ry + 109.0f), tfSmall, pal.textMuted);
            ry += 124.0f;

            drawCard(D2D1::RectF(rx, ry, rx + rw, y + gridCardH));
            drawTxt(L"\xE946", D2D1::RectF(rx + 18.0f, ry + 14.0f, rx + 40.0f, ry + 36.0f), tfIconSm, pal.accent);
            drawTxt(L"Tip", D2D1::RectF(rx + 46.0f, ry + 14.0f, rx + rw - 18.0f, ry + 34.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Move the cursor flush against any active monitor edge or corner and scroll. Trigger width can be adjusted in Settings.",
                    D2D1::RectF(rx + 20.0f, ry + 40.0f, rx + rw - 20.0f, y + gridCardH - 12.0f), tfSmallWrap, pal.textMuted);

            float ty = y + gridCardH + 14.0f, tCardH = 72.0f;
            drawCard(D2D1::RectF(cx, ty, cx + cw, ty + tCardH));
            drawTxt(L"\xE962", D2D1::RectF(cx + 18.0f, ty, cx + 44.0f, ty + tCardH), tfIcon, pal.textSecondary);
            float rightCursor = cx + cw - 18.0f;
            if (cfg.taskbarMidAction == TM_CUSTOM) {
                bool capTb = g_capturingKey.load() && g_captureTarget.load() == CAP_TASKBAR_CUSTOM;
                float kbW = 148.0f;
                drawBtn(D2D1::RectF(rightCursor - kbW, ty + 19.0f, rightCursor, ty + 53.0f),
                        capTb ? L"Press keys..." : ShortcutToName(cfg.taskbarCustomMods, cfg.taskbarCustomVk),
                        CID_TASKBAR_CUSTOM_KEY, capTb);
                rightCursor -= kbW + 10.0f;
            }
            float ddW = 190.0f;
            drawCombo(D2D1::RectF(rightCursor - ddW, ty + 19.0f, rightCursor, ty + 53.0f),
                      GetTaskbarMidName(cfg.taskbarMidAction), CID_TASKBAR_MID_DD);
            rightCursor -= ddW + 16.0f;
            drawTxt(L"Taskbar middle-click", D2D1::RectF(cx + 52.0f, ty + 16.0f, rightCursor, ty + 36.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Action performed when middle-clicking empty taskbar space.", D2D1::RectF(cx + 52.0f, ty + 37.0f, rightCursor, ty + 56.0f), tfSmall, pal.textMuted);

        } else if (activePage == PAGE_BOSS) {
            float y = topY;

            if (bossView == BVM_MAIN) {
                drawTxt(L"Boss Key", D2D1::RectF(cx, y, cx + 260.0f, y + 36.0f), tfTitle, pal.textPrimary);
                if (hiddenCount > 0) {
                    drawBtn(D2D1::RectF(cx + cw - 148.0f, y + 2.0f, cx + cw, y + 34.0f),
                            L"Restore All (" + std::to_wstring(hiddenCount) + L")", CID_BOSS_RESTORE_ALL, true);
                }
                y += 48.0f;

                drawCard(D2D1::RectF(cx, y, cx + cw, y + 58.0f));
                drawTxt(L"\xED1A", D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + 58.0f), tfIcon, pal.textSecondary);
                drawTxt(L"Auto-Mute", D2D1::RectF(cx + 54.0f, y, cx + 132.0f, y + 58.0f), tfBody, pal.textPrimary);
                drawToggle(cx + 134.0f, y + 19.0f, cfg.bossAutoMute, CID_BOSS_MUTE, 0, false);

                drawTxt(L"Pause Media", D2D1::RectF(cx + 202.0f, y, cx + 294.0f, y + 58.0f), tfBody, pal.textPrimary);
                drawToggle(cx + 296.0f, y + 19.0f, cfg.bossAutoPause, CID_BOSS_PAUSE, 0, false);

                drawBtn(D2D1::RectF(cx + cw - 122.0f, y + 12.0f, cx + cw - 16.0f, y + 46.0f),
                        L"+ Add App", CID_BOSS_ADD_APP, true);
                y += 70.0f;

                int total = static_cast<int>(cfg.bossPresets.size());
                if (total == 0) {
                    drawCard(D2D1::RectF(cx, y, cx + cw, y + 168.0f));
                    drawTxt(L"\xED1A", D2D1::RectF(cx, y + 26.0f, cx + cw, y + 62.0f), tfIconLg, pal.textMuted);
                    drawTxt(L"No app presets configured yet",
                            D2D1::RectF(cx + 20.0f, y + 66.0f, cx + cw - 20.0f, y + 92.0f), tfSmallCenter, pal.textPrimary);
                    drawTxt(L"Add an app to bind separate Hide & Unhide keys with optional NumLock safety.",
                            D2D1::RectF(cx + 50.0f, y + 94.0f, cx + cw - 50.0f, y + 118.0f), tfSmallCenter, pal.textMuted);
                    drawBtn(D2D1::RectF(cx + cw * 0.5f - 62.0f, y + 122.0f, cx + cw * 0.5f + 62.0f, y + 154.0f),
                            L"+ Add App", CID_BOSS_ADD_APP, true);
                } else {
                    float rowH = 72.0f, gap = 6.0f;
                    float totalH = total * rowH + (total - 1) * gap;
                    float viewH = dipH - y - 16.0f;
                    float maxS = std::max(0.0f, totalH - viewH);
                    bossScrollTarget = std::clamp(bossScrollTarget, 0.0f, maxS);
                    bossScroll = std::clamp(bossScroll, 0.0f, maxS);

                    rt->PushAxisAlignedClip(D2D1::RectF(cx - 2.0f, y, dipW - 4.0f, dipH - 10.0f), D2D1_ANTIALIAS_MODE_ALIASED);
                    for (int idx = 0; idx < total; ++idx) {
                        const auto& p = cfg.bossPresets[idx];
                        float ry = y - bossScroll + idx * (rowH + gap);
                        if (ry + rowH < y || ry > dipH) continue;

                        drawCard(D2D1::RectF(cx, ry, cx + cw, ry + rowH));
                        drawAppIcon(D2D1::RectF(cx + 16.0f, ry + 18.0f, cx + 52.0f, ry + 54.0f),
                                    p.exeName, p.displayName, p.exePath);

                        // Right-to-left clean action cluster (no crammed middle pill!)
                        float rcEdge = cx + cw - 12.0f;
                        drawIconBtn(D2D1::RectF(rcEdge - 32.0f, ry + 20.0f, rcEdge, ry + 52.0f), L"\xE74D", CID_BOSS_PRESET_DELETE, idx, true);
                        rcEdge -= 38.0f;
                        drawIconBtn(D2D1::RectF(rcEdge - 32.0f, ry + 20.0f, rcEdge, ry + 52.0f), L"\xE70F", CID_BOSS_PRESET_EDIT, idx, false);
                        rcEdge -= 46.0f;
                        drawToggle(rcEdge - 40.0f, ry + 26.0f, p.enabled, CID_BOSS_PRESET_TOGGLE, idx, true);
                        rcEdge -= 86.0f;

                        // Clean, minimal read-only Hide & Unhide keycap badges (use pencil icon to edit)
                        std::wstring hideLbl   = ShortcutToName(p.hideKeyMods, p.hideKeyVk);
                        std::wstring unhideLbl = ShortcutToName(p.unhideKeyMods, p.unhideKeyVk);
                        float unhideW = std::clamp(static_cast<float>(unhideLbl.size()) * 7.2f + 22.0f, 82.0f, 138.0f);
                        float hideW   = std::clamp(static_cast<float>(hideLbl.size()) * 7.2f + 22.0f, 82.0f, 138.0f);

                        auto drawKeycap = [&](D2D1_RECT_F kr, const std::wstring& lbl) {
                            fillRR(kr, 4.0f, WithAlpha(pal.ctrlBg, pal.dark ? 0.042f : 0.62f));
                            strokeRR(kr, 4.0f, pal.ctrlBorder, 1.0f);
                            drawTxt(lbl, kr, tfSmallCenter, pal.textSecondary);
                        };

                        D2D1_RECT_F unhideChip = D2D1::RectF(rcEdge - unhideW, ry + 32.0f, rcEdge, ry + 56.0f);
                        drawTxt(L"Unhide key", D2D1::RectF(unhideChip.left, ry + 13.0f, unhideChip.right, ry + 30.0f), tfSmall, pal.textMuted);
                        drawKeycap(unhideChip, unhideLbl);
                        rcEdge -= unhideW + 10.0f;

                        D2D1_RECT_F hideChip = D2D1::RectF(rcEdge - hideW, ry + 32.0f, rcEdge, ry + 56.0f);
                        drawTxt(L"Hide key", D2D1::RectF(hideChip.left, ry + 13.0f, hideChip.right, ry + 30.0f), tfSmall, pal.textMuted);
                        drawKeycap(hideChip, hideLbl);
                        rcEdge -= hideW + 16.0f;

                        bool isHidden = hiddenByExe.count(p.exeName) > 0;
                        float nameRight = rcEdge - (isHidden ? 60.0f : 0.0f);
                        drawTxt(p.displayName, D2D1::RectF(cx + 66.0f, ry + 16.0f, nameRight, ry + 36.0f), tfBodyMed, pal.textPrimary);
                        if (isHidden) {
                            drawChip(D2D1::RectF(rcEdge - 54.0f, ry + 17.0f, rcEdge, ry + 36.0f), L"Hidden", pal.amberBg, pal.amberText);
                        }
                        std::wstring sub = p.exeName;
                        std::wstring nlCap = GetNumLockCaption(p.numLockRule);
                        if (!nlCap.empty()) sub += L"  ·  " + nlCap;
                        drawTxt(sub, D2D1::RectF(cx + 66.0f, ry + 38.0f, rcEdge, ry + 56.0f), tfSmall, pal.textMuted);
                    }
                    rt->PopAxisAlignedClip();
                    drawScrollBar(1, dipW - 4.0f, y, dipH - 16.0f, totalH, viewH, bossScroll);
                }

            } else if (bossView == BVM_PICK_APP) {
                D2D1_RECT_F bcRoot = D2D1::RectF(cx, y, cx + 122.0f, y + 36.0f);
                controls.push_back({bcRoot, CID_BOSS_BREADCRUMB_MAIN, 0});
                drawTxt(L"Boss Key", bcRoot, tfTitle, isHov(CID_BOSS_BREADCRUMB_MAIN) ? pal.textPrimary : pal.textMuted);
                drawTxt(L"\xE76C", D2D1::RectF(cx + 124.0f, y + 2.0f, cx + 144.0f, y + 36.0f), tfIconSm, pal.textMuted);
                drawTxt(L"Add App", D2D1::RectF(cx + 148.0f, y, cx + 340.0f, y + 36.0f), tfTitle, pal.textPrimary);
                y += 48.0f;

                // Equal-width WinUI 3 SelectorBar tab rail with animated connected accent pill
                constexpr float kTabW = 132.0f;
                constexpr float kTabGap = 4.0f;
                constexpr float kTabPad = 3.0f;
                float railW = kTabPad * 2.0f + kTabW * 2.0f + kTabGap;
                D2D1_RECT_F rail = D2D1::RectF(cx, y, cx + railW, y + 36.0f);
                fillRR(rail, 5.0f, pal.monitorFrameBg);
                strokeRR(rail, 5.0f, pal.cardBorder, 1.0f);

                drawTabBtn(D2D1::RectF(cx + kTabPad, y + kTabPad, cx + kTabPad + kTabW, y + 36.0f - kTabPad),
                           L"Active Apps", CID_BOSS_PICK_TAB_ACTIVE, bossPickerTab == 0);
                drawTabBtn(D2D1::RectF(cx + kTabPad + kTabW + kTabGap, y + kTabPad, cx + kTabPad + kTabW * 2.0f + kTabGap, y + 36.0f - kTabPad),
                           L"Installed Apps", CID_BOSS_PICK_TAB_INSTALLED, bossPickerTab == 1);

                // Smooth connected stretch-and-glide accent indicator
                float indL = (pickerPillR > pickerPillL) ? (cx + pickerPillL)
                                                         : (cx + ((bossPickerTab == 0) ? kTabPad : (kTabPad + kTabW + kTabGap)) + 18.0f);
                float indR = (pickerPillR > pickerPillL) ? (cx + pickerPillR)
                                                         : (indL + kTabW - 36.0f);
                fillRR(D2D1::RectF(indL, y + 36.0f - 5.0f, indR, y + 36.0f - 2.0f), 1.5f, pal.accent);

                auto filtered = GetFilteredCandidates();
                int total = static_cast<int>(filtered.size());

                std::wstring countTxt = std::to_wstring(total) + (total == 1 ? L" app" : L" apps");
                drawTxt(countTxt, D2D1::RectF(cx + railW + 12.0f, y, cx + cw - 156.0f, y + 36.0f), tfSmall, pal.textMuted);

                drawBtn(D2D1::RectF(cx + cw - 144.0f, y + 1.0f, cx + cw, y + 35.0f), L"Browse .exe...", CID_BOSS_PICK_CUSTOM_EXE, false);
                y += 46.0f;

                D2D1_RECT_F searchBox = D2D1::RectF(cx, y, cx + cw, y + 34.0f);
                controls.push_back({
                    D2D1::RectF(searchBox.left, searchBox.top,
                                appSearchQuery.empty() ? searchBox.right : (searchBox.right - 32.0f),
                                searchBox.bottom),
                    CID_BOSS_PICK_SEARCH, 0});
                bool editingSearch = (hwndEdit != nullptr && editingCol == EDIT_APP_SEARCH);
                drawWinUI3TextBox(searchBox, appSearchQuery.empty() ? L"Search apps or process name..." : appSearchQuery,
                                  editingSearch, getHovAmt(CID_BOSS_PICK_SEARCH, 0),
                                  appSearchQuery.empty(), L"\xE721", nullptr);
                if (!appSearchQuery.empty()) {
                    D2D1_RECT_F clrR = D2D1::RectF(cx + cw - 30.0f, y + 3.0f, cx + cw - 4.0f, y + 31.0f);
                    controls.push_back({clrR, CID_BOSS_PICK_SEARCH_CLEAR, 0});
                    float cHov = getHovAmt(CID_BOSS_PICK_SEARCH_CLEAR, 0);
                    if (cHov > 0.004f) { D2D1_COLOR_F bg = pal.ctrlHover; bg.a *= cHov; fillRR(clrR, 4.0f, bg); }
                    drawTxt(L"\xE711", clrR, tfIconSm, ColorLerp(pal.textMuted, pal.textPrimary, cHov));
                }
                y += 44.0f;

                float cardBottom = dipH - 16.0f;
                drawCard(D2D1::RectF(cx, y, cx + cw, cardBottom));

                float rowH = 48.0f;
                float innerH = (cardBottom - y) - 12.0f;
                float totalH = total * rowH;
                float maxS = std::max(0.0f, totalH - innerH);
                pickerScrollTarget = std::clamp(pickerScrollTarget, 0.0f, maxS);
                pickerScroll = std::clamp(pickerScroll, 0.0f, maxS);

                if (total == 0) {
                    drawTxt(appSearchQuery.empty()
                                ? L"No apps found in this tab. Try switching tabs or Browse .exe."
                                : L"No matching apps found for your search.",
                            D2D1::RectF(cx + 24.0f, y + 24.0f, cx + cw - 24.0f, y + 56.0f), tfBody, pal.textMuted);
                } else {
                    float tabEase = 1.0f - std::pow(1.0f - pickerTabAnimT, 3.0f);
                    float slideX = (1.0f - tabEase) * (pickerTabDir * 14.0f);

                    float listRightInset = (maxS > 1.0f) ? 14.0f : 8.0f;
                    rt->PushAxisAlignedClip(D2D1::RectF(cx + 2.0f, y + 4.0f, cx + cw - 2.0f, cardBottom - 4.0f),
                                            D2D1_ANTIALIAS_MODE_ALIASED);
                    rt->SetTransform(D2D1::Matrix3x2F::Translation(slideX, (1.0f - ease) * 8.0f));
                    for (int idx = 0; idx < total; ++idx) {
                        const auto& item = filtered[idx];
                        float ry = y + 6.0f - pickerScroll + idx * rowH;
                        if (ry + rowH < y || ry > cardBottom) continue;

                        D2D1_RECT_F rr = D2D1::RectF(cx + 8.0f, ry + 2.0f, cx + cw - listRightInset, ry + rowH - 2.0f);
                        controls.push_back({rr, CID_BOSS_PICK_ITEM, idx});
                        float hAmt = getHovAmt(CID_BOSS_PICK_ITEM, idx);
                        bool prs = isPressed(CID_BOSS_PICK_ITEM, idx);
                        if (prs) {
                            fillRR(rr, 5.0f, pal.navPressed);
                        } else if (hAmt > 0.004f) {
                            D2D1_COLOR_F hc = pal.navHover;
                            hc.a *= hAmt;
                            fillRR(rr, 5.0f, hc);
                        }

                        drawAppIcon(D2D1::RectF(rr.left + 10.0f, ry + 11.0f, rr.left + 36.0f, ry + 37.0f),
                                    item.exeName, item.displayName, item.exePath);
                        drawTxt(item.displayName, D2D1::RectF(rr.left + 48.0f, ry, cx + cw * 0.54f, ry + rowH),
                                tfBody, prs ? WithAlpha(pal.textPrimary, 0.80f) : pal.textPrimary);
                        drawTxt(item.exeName, D2D1::RectF(cx + cw * 0.56f, ry, rr.right - 34.0f, ry + rowH),
                                tfSmall, pal.textMuted);
                        drawTxt(L"\xE76C", D2D1::RectF(rr.right - 28.0f, ry, rr.right - 8.0f, ry + rowH),
                                tfIconSm, ColorLerp(pal.textMuted, pal.textPrimary, hAmt));

                        if (idx + 1 < total && hAmt < 0.05f && !prs) {
                            setCol(WithAlpha(pal.divider, pal.dark ? 0.045f : 0.04f));
                            rt->DrawLine(D2D1::Point2F(rr.left + 48.0f, ry + rowH),
                                         D2D1::Point2F(rr.right - 10.0f, ry + rowH), br, 1.0f);
                        }
                    }
                    rt->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, (1.0f - ease) * 8.0f));
                    rt->PopAxisAlignedClip();
                    drawScrollBar(2, cx + cw - 2.0f, y + 6.0f, cardBottom - 6.0f, totalH, innerH, pickerScroll);
                }

            } else if (bossView == BVM_CONFIG_PRESET) {
                D2D1_RECT_F bc1 = D2D1::RectF(cx, y, cx + 122.0f, y + 36.0f);
                controls.push_back({bc1, CID_BOSS_BREADCRUMB_MAIN, 0});
                drawTxt(L"Boss Key", bc1, tfTitle, isHov(CID_BOSS_BREADCRUMB_MAIN) ? pal.textPrimary : pal.textMuted);
                drawTxt(L"\xE76C", D2D1::RectF(cx + 124.0f, y + 2.0f, cx + 144.0f, y + 36.0f), tfIconSm, pal.textMuted);
                drawTxt(editingPresetIdx >= 0 ? L"Edit Preset" : L"Configure Preset",
                        D2D1::RectF(cx + 148.0f, y, cx + cw, y + 36.0f), tfTitle, pal.textPrimary);
                y += 48.0f;

                float cardH = 62.0f, gap = 5.0f;
                float cy = y;
                float ctrlW = 244.0f;
                float ctrlR = cx + cw - 16.0f;
                float ctrlX = ctrlR - ctrlW;

                drawCard(D2D1::RectF(cx, cy, cx + cw, cy + cardH));
                drawAppIcon(D2D1::RectF(cx + 16.0f, cy + 14.0f, cx + 50.0f, cy + 48.0f),
                            draftPreset.exeName, draftPreset.displayName, draftPreset.exePath);
                drawTxt(L"Preset name", D2D1::RectF(cx + 62.0f, cy + 12.0f, ctrlX - 12.0f, cy + 32.0f), tfBodyMed, pal.textPrimary);
                drawTxt(draftPreset.exeName, D2D1::RectF(cx + 62.0f, cy + 33.0f, ctrlX - 12.0f, cy + 51.0f), tfSmall, pal.textMuted);
                D2D1_RECT_F nb = D2D1::RectF(ctrlX, cy + 15.0f, ctrlR, cy + 47.0f);
                controls.push_back({nb, CID_BOSS_CFG_NAME, 0});
                drawWinUI3TextBox(nb, draftPreset.displayName, hwndEdit != nullptr && editingCol == EDIT_BOSS_NAME,
                                  getHovAmt(CID_BOSS_CFG_NAME, 0), false, nullptr, L"\xE70F");
                cy += cardH + gap;

                auto drawBindCard = [&](PCWSTR icon, PCWSTR title, PCWSTR desc, int capTgt, int vk, int mods, int btnCid, int clrCid) {
                    drawCard(D2D1::RectF(cx, cy, cx + cw, cy + cardH));
                    drawTxt(icon, D2D1::RectF(cx + 18.0f, cy, cx + 44.0f, cy + cardH), tfIcon, pal.textSecondary);
                    drawTxt(title, D2D1::RectF(cx + 54.0f, cy + 12.0f, ctrlX - 12.0f, cy + 32.0f), tfBodyMed, pal.textPrimary);
                    drawTxt(desc, D2D1::RectF(cx + 54.0f, cy + 33.0f, ctrlX - 12.0f, cy + 51.0f), tfSmall, pal.textMuted);
                    bool cap = g_capturingKey.load() && g_captureTarget.load() == capTgt;
                    float clrW = (vk != 0 && !cap) ? 30.0f : 0.0f;
                    drawBtn(D2D1::RectF(ctrlX, cy + 15.0f, ctrlR - clrW - (clrW > 0 ? 6.0f : 0.0f), cy + 47.0f),
                            cap ? L"Press key or mouse button..." : ShortcutToName(mods, vk), btnCid, cap);
                    if (clrW > 0) drawIconBtn(D2D1::RectF(ctrlR - clrW, cy + 16.0f, ctrlR, cy + 46.0f), L"\xE711", clrCid, 0, true);
                    cy += cardH + gap;
                };

                drawBindCard(L"\xED1A", L"Hide key",
                             L"Arrow keys, Numpad, combos, or mouse buttons.", CAP_BOSS_HIDE,
                             draftPreset.hideKeyVk, draftPreset.hideKeyMods, CID_BOSS_CFG_HIDE_KEY, CID_BOSS_CFG_HIDE_CLEAR);

                drawBindCard(L"\xE7B3", L"Unhide key",
                             L"Use the same binding to toggle hide & unhide.", CAP_BOSS_UNHIDE,
                             draftPreset.unhideKeyVk, draftPreset.unhideKeyMods, CID_BOSS_CFG_UNHIDE_KEY, CID_BOSS_CFG_UNHIDE_CLEAR);

                drawCard(D2D1::RectF(cx, cy, cx + cw, cy + cardH));
                drawTxt(L"\xE72E", D2D1::RectF(cx + 18.0f, cy, cx + 44.0f, cy + cardH), tfIcon, pal.textSecondary);
                drawTxt(L"NumLock safety", D2D1::RectF(cx + 54.0f, cy + 12.0f, ctrlX - 12.0f, cy + 32.0f), tfBodyMed, pal.textPrimary);
                drawTxt(L"Require NumLock OFF or ON before unhiding.", D2D1::RectF(cx + 54.0f, cy + 33.0f, ctrlX - 12.0f, cy + 51.0f), tfSmall, pal.textMuted);
                drawCombo(D2D1::RectF(ctrlX, cy + 15.0f, ctrlR, cy + 47.0f), GetNumLockRuleName(draftPreset.numLockRule), CID_BOSS_CFG_NUMLOCK_DD);
                cy += cardH + 18.0f;

                if (draftPreset.hideKeyVk == 0 && draftPreset.unhideKeyVk == 0) {
                    drawTxt(L"Tip: Bind at least a Hide or Unhide key so this preset can trigger.",
                            D2D1::RectF(cx + 2.0f, cy + 5.0f, cx + cw - 236.0f, cy + 28.0f), tfSmall, pal.textMuted);
                }
                drawBtn(D2D1::RectF(cx + cw - 216.0f, cy, cx + cw - 122.0f, cy + 34.0f), L"Cancel", CID_BOSS_CFG_CANCEL, false);
                drawBtn(D2D1::RectF(cx + cw - 114.0f, cy, cx + cw, cy + 34.0f), L"Save Preset", CID_BOSS_CFG_SUBMIT, true);
            }

        } else if (activePage == PAGE_PHRASE) {
            float y = topY;
            drawTxt(L"Phrase Replace", D2D1::RectF(cx, y, cx + 280.0f, y + 36.0f), tfTitle, pal.textPrimary);
            drawBtn(D2D1::RectF(cx + cw - 120.0f, y + 2.0f, cx + cw, y + 34.0f), L"+ Add Phrase", CID_PHRASE_ADD, true);
            y += 40.0f;
            drawTxt(L"Click any Trigger or Replacement cell to edit inline. Dynamic tokens: {DATE} and {TIME}.",
                    D2D1::RectF(cx, y, cx + cw, y + 20.0f), tfSmall, pal.textMuted);
            y += 28.0f;

            float cardBottom = dipH - 16.0f;
            drawCard(D2D1::RectF(cx, y, cx + cw, cardBottom));

            float colToggleX = cx + 18.0f;
            float colInX     = cx + 76.0f;
            float colInR     = cx + std::min(256.0f, cw * 0.35f);
            float colOutX    = colInR + 14.0f;
            float colOutR    = cx + cw - 60.0f;
            float colDelX    = cx + cw - 52.0f;

            drawTxt(L"Active",      D2D1::RectF(colToggleX, y + 10.0f, colInX, y + 34.0f), tfSmall, pal.textSecondary);
            drawTxt(L"Trigger",     D2D1::RectF(colInX, y + 10.0f, colInR, y + 34.0f), tfSmall, pal.textSecondary);
            drawTxt(L"Replacement", D2D1::RectF(colOutX, y + 10.0f, colOutR, y + 34.0f), tfSmall, pal.textSecondary);
            y += 40.0f;
            setCol(pal.divider);
            rt->DrawLine(D2D1::Point2F(cx + 12.0f, y), D2D1::Point2F(cx + cw - 12.0f, y), br, 1.0f);

            int total = static_cast<int>(cfg.phrases.size());
            float rowH = 48.0f;
            float innerH = cardBottom - y - 6.0f;
            float totalH = total * rowH;
            float maxS = std::max(0.0f, totalH - innerH);
            phraseScrollTarget = std::clamp(phraseScrollTarget, 0.0f, maxS);
            phraseScroll = std::clamp(phraseScroll, 0.0f, maxS);

            if (total == 0) {
                drawTxt(L"No phrases yet. Click + Add Phrase to create your first text shortcut.",
                        D2D1::RectF(cx + 24.0f, y + 24.0f, cx + cw - 24.0f, y + 56.0f), tfBody, pal.textMuted);
            } else {
                rt->PushAxisAlignedClip(D2D1::RectF(cx + 2.0f, y + 1.0f, cx + cw - 14.0f, cardBottom - 4.0f), D2D1_ANTIALIAS_MODE_ALIASED);
                for (int idx = 0; idx < total; ++idx) {
                    const auto& p = cfg.phrases[idx];
                    float ry = y - phraseScroll + idx * rowH;
                    if (ry + rowH < y || ry > cardBottom) continue;

                    drawToggle(colToggleX, ry + 14.0f, p.enabled, CID_PHRASE_TOGGLE, idx, false);

                    D2D1_RECT_F inRect = D2D1::RectF(colInX, ry + 8.0f, colInR, ry + rowH - 8.0f);
                    controls.push_back({inRect, CID_PHRASE_EDIT_IN, idx});
                    drawWinUI3TextBox(inRect, p.input.empty() ? L"trigger" : p.input,
                                      hwndEdit != nullptr && editingRowIdx == idx && editingCol == EDIT_PHRASE_IN,
                                      getHovAmt(CID_PHRASE_EDIT_IN, idx), p.input.empty());

                    D2D1_RECT_F outRect = D2D1::RectF(colOutX, ry + 8.0f, colOutR, ry + rowH - 8.0f);
                    controls.push_back({outRect, CID_PHRASE_EDIT_OUT, idx});
                    drawWinUI3TextBox(outRect, p.output.empty() ? L"replacement text" : p.output,
                                      hwndEdit != nullptr && editingRowIdx == idx && editingCol == EDIT_PHRASE_OUT,
                                      getHovAmt(CID_PHRASE_EDIT_OUT, idx), p.output.empty());

                    drawIconBtn(D2D1::RectF(colDelX, ry + 9.0f, colDelX + 32.0f, ry + rowH - 9.0f),
                                L"\xE74D", CID_PHRASE_DELETE, idx, true);

                    if (idx + 1 < total) {
                        setCol(pal.divider);
                        rt->DrawLine(D2D1::Point2F(cx + 12.0f, ry + rowH), D2D1::Point2F(cx + cw - 12.0f, ry + rowH), br, 1.0f);
                    }
                }
                rt->PopAxisAlignedClip();
                drawScrollBar(3, cx + cw - 2.0f, y + 4.0f, cardBottom - 6.0f, totalH, innerH, phraseScroll);
            }

        } else if (activePage == PAGE_SETTINGS) {
            float headerH = topY + 46.0f;
            drawTxt(L"Settings", D2D1::RectF(cx, topY, cx + 260.0f, topY + 36.0f), tfTitle, pal.textPrimary);

            float cardH = 62.0f, gap = 4.0f, secH = 30.0f;
            float totalContentH = secH * 4.0f + cardH * 10.0f + gap * 10.0f + 44.0f;
            float viewH = dipH - headerH - 12.0f;
            float maxS = std::max(0.0f, totalContentH - viewH);
            settingsScrollTarget = std::clamp(settingsScrollTarget, 0.0f, maxS);
            settingsScroll = std::clamp(settingsScroll, 0.0f, maxS);

            rt->PushAxisAlignedClip(D2D1::RectF(cx - 2.0f, headerH, dipW - 4.0f, dipH - 10.0f), D2D1_ANTIALIAS_MODE_ALIASED);
            float y = headerH - settingsScroll;
            auto visY = [&](float rowTop) { return rowTop + cardH > headerH && rowTop < dipH - 10.0f; };
            auto drawSec = [&](PCWSTR title) {
                drawTxt(title, D2D1::RectF(cx + 2.0f, y + 6.0f, cx + cw, y + secH), tfSection, pal.textPrimary);
                y += secH;
            };
            auto drawTogRow = [&](PCWSTR icon, PCWSTR title, PCWSTR desc, bool on, int cid) {
                drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
                drawTxt(icon, D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + cardH), tfIcon, pal.textSecondary);
                drawTxt(title, D2D1::RectF(cx + 54.0f, y + 12.0f, cx + cw - 110.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
                drawTxt(desc, D2D1::RectF(cx + 54.0f, y + 33.0f, cx + cw - 110.0f, y + 51.0f), tfSmall, pal.textMuted);
                if (visY(y)) drawToggle(cx + cw - 58.0f, y + 21.0f, on, cid);
                y += cardH + gap;
            };

            drawSec(L"General");
            drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
            drawTxt(L"\xE765", D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + cardH), tfIcon, pal.textSecondary);
            drawTxt(L"Open PowerHub hotkey", D2D1::RectF(cx + 54.0f, y + 12.0f, cx + cw - 220.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Global shortcut to show or hide the dashboard window.", D2D1::RectF(cx + 54.0f, y + 33.0f, cx + cw - 220.0f, y + 51.0f), tfSmall, pal.textMuted);
            if (visY(y)) {
                bool capDash = g_capturingKey.load() && g_captureTarget.load() == CAP_DASH_HOTKEY;
                drawBtn(D2D1::RectF(cx + cw - 190.0f, y + 14.0f, cx + cw - 16.0f, y + 48.0f),
                        capDash ? L"Press shortcut..." : ShortcutToName(cfg.dashHotkeyMods, cfg.dashHotkeyVk),
                        CID_SET_DASH_HOTKEY, capDash);
            }
            y += cardH + gap;

            drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
            drawTxt(L"\xE790", D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + cardH), tfIcon, pal.textSecondary);
            drawTxt(L"App theme", D2D1::RectF(cx + 54.0f, y + 12.0f, cx + cw - 220.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Follow Windows system theme or force Dark / Light mode.", D2D1::RectF(cx + 54.0f, y + 33.0f, cx + cw - 220.0f, y + 51.0f), tfSmall, pal.textMuted);
            if (visY(y)) drawCombo(D2D1::RectF(cx + cw - 190.0f, y + 14.0f, cx + cw - 16.0f, y + 48.0f), GetThemeName(cfg.themeMode), CID_SET_THEME_DD);
            y += cardH + gap;

            drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
            drawTxt(L"\xE8B7", D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + cardH), tfIcon, pal.textSecondary);
            drawTxt(L"Configuration file", D2D1::RectF(cx + 54.0f, y + 12.0f, cx + cw - 180.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"%APPDATA%\\PowerHub\\config.ini", D2D1::RectF(cx + 54.0f, y + 33.0f, cx + cw - 180.0f, y + 51.0f), tfSmall, pal.textMuted);
            if (visY(y)) drawBtn(D2D1::RectF(cx + cw - 156.0f, y + 14.0f, cx + cw - 16.0f, y + 48.0f), L"Open Folder", CID_SET_OPEN_CFG, false);
            y += cardH + 10.0f;

            drawSec(L"Window utilities");
            drawTogRow(L"\xE7B3", L"Alt + Mouse Wheel opacity", L"Hold Alt and scroll over any window to adjust transparency (5%–100%).", cfg.enableAltScrollOpacity, CID_SET_ALT_OPACITY);
            drawTogRow(L"\xE718", L"ScrollLock always-on-top", L"Press ScrollLock to pin or unpin the active window above all others.", cfg.enableScrollLockPin, CID_SET_SCROLL_PIN);
            drawTogRow(L"\xE7E7", L"HUD feedback toasts", L"Show a compact floating pill when changing opacity or pinning windows.", cfg.showHudToasts, CID_SET_TOASTS);
            y += 6.0f;

            drawSec(L"Behavior");
            drawTogRow(L"\xE7FC", L"FPS game safe mode", L"Pause Screen Border wheel gestures automatically when cursor is hidden.", cfg.fpsSafeMode, CID_SET_FPS_SAFE);
            drawTogRow(L"\xE8AC", L"Phrase Replace engine", L"Expand enabled text triggers automatically as you type.", cfg.enablePhrases, CID_SET_PHRASES_EN);

            drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
            drawTxt(L"\xE740", D2D1::RectF(cx + 18.0f, y, cx + 44.0f, y + cardH), tfIcon, pal.textSecondary);
            drawTxt(L"Border trigger width", D2D1::RectF(cx + 54.0f, y + 12.0f, cx + 260.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Active zone thickness along each screen edge.", D2D1::RectF(cx + 54.0f, y + 33.0f, cx + 290.0f, y + 51.0f), tfSmall, pal.textMuted);

            float valR = cx + cw - 16.0f, valL = valR - 50.0f;
            drawChip(D2D1::RectF(valL, y + 20.0f, valR, y + 42.0f), std::to_wstring(cfg.edgeSensitivityPx) + L" px", pal.ctrlBg, pal.textPrimary);
            float sx = std::max(cx + 298.0f, cx + cw - 294.0f), sw = (valL - 14.0f) - sx;
            sensSliderRect = D2D1::RectF(sx, y + 16.0f, sx + sw, y + 46.0f);
            if (visY(y)) controls.push_back({sensSliderRect, CID_SET_SENS_SLIDER, 0});
            float norm = static_cast<float>(cfg.edgeSensitivityPx - 3) / 17.0f, knobX = sx + norm * sw;
            fillRR(D2D1::RectF(sx, y + 29.0f, sx + sw, y + 33.0f), 2.0f, pal.ctrlBorder);
            fillRR(D2D1::RectF(sx, y + 29.0f, knobX, y + 33.0f), 2.0f, pal.accent);
            float sHov = visY(y) ? getHovAmt(CID_SET_SENS_SLIDER, 0) : 0.0f;
            setCol(pal.cardBgHover); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, y + 31.0f), 9.5f, 9.5f), br);
            strokeRR(D2D1::RectF(knobX - 9.5f, y + 21.5f, knobX + 9.5f, y + 40.5f), 9.5f, pal.ctrlBorder, 1.0f);
            setCol(pal.accent); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, y + 31.0f), draggingSens ? 6.0f : (4.8f + sHov * 1.1f), draggingSens ? 6.0f : (4.8f + sHov * 1.1f)), br);
            y += cardH + 10.0f;

            drawSec(L"About");
            drawCard(D2D1::RectF(cx, y, cx + cw, y + cardH));
            DrawPowerHubLogo(rt, D2D1::RectF(cx + 16.0f, y + 14.0f, cx + 50.0f, y + 48.0f));
            drawTxt(std::wstring(L"PowerHub ") + kVersionStr, D2D1::RectF(cx + 62.0f, y + 12.0f, cx + cw - 190.0f, y + 32.0f), tfBodyMed, pal.textPrimary);
            drawTxt(L"Native Windows 11 Windhawk utility · MIT License · neel0012-r", D2D1::RectF(cx + 62.0f, y + 33.0f, cx + cw - 190.0f, y + 51.0f), tfSmall, pal.textMuted);
            if (visY(y)) {
                drawBtn(D2D1::RectF(cx + cw - 178.0f, y + 14.0f, cx + cw - 16.0f, y + 48.0f),
                        hiddenCount > 0 ? L"Restore Hidden (" + std::to_wstring(hiddenCount) + L")" : L"No Hidden Windows",
                        CID_SET_RESTORE_ALL, hiddenCount > 0, 0, hiddenCount > 0);
            }

            rt->PopAxisAlignedClip();
            drawScrollBar(4, dipW - 4.0f, headerH + 2.0f, dipH - 12.0f, totalContentH, viewH, settingsScroll);
        }

        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        rt->PopAxisAlignedClip();

        // Floating ComboBox Flyout
        if (dropdown.open && !dropdown.items.empty()) {
            float dEase = 1.0f - std::pow(1.0f - dropdownAnimT, 3.0f);
            float aTop = dropdown.anchorRect.top + (dropdown.menuRect.top - dropdown.anchorRect.top) * dEase;
            float aBot = dropdown.anchorRect.bottom + (dropdown.menuRect.bottom - dropdown.anchorRect.bottom) * dEase;
            D2D1_RECT_F animBox = D2D1::RectF(dropdown.menuRect.left, aTop, dropdown.menuRect.right, aBot);

            for (int sl = 3; sl >= 1; --sl) {
                float pad = sl * 2.5f;
                D2D1_RECT_F sh = D2D1::RectF(animBox.left - pad, animBox.top + sl * 1.2f, animBox.right + pad, animBox.bottom + pad + sl * 1.5f);
                fillRR(sh, 8.0f + pad * 0.5f, D2D1::ColorF(0, 0, 0, (pal.dark ? 0.14f : 0.055f) * (4 - sl) * 0.45f * dEase));
            }
            fillRR(animBox, 6.0f, pal.popupBg);
            strokeRR(animBox, 6.0f, pal.popupBorder, 1.0f);

            rt->PushAxisAlignedClip(animBox, D2D1_ANTIALIAS_MODE_ALIASED);
            float itemH = 34.0f, iy = dropdown.menuRect.top + 4.0f;
            for (int i = 0; i < static_cast<int>(dropdown.items.size()); ++i) {
                D2D1_RECT_F ir = D2D1::RectF(dropdown.menuRect.left + 4.0f, iy + 1.0f, dropdown.menuRect.right - 4.0f, iy + itemH - 1.0f);
                bool isSel = (i == dropdown.selectedIdx);
                float ddHov = getHovAmt(CID_DD_ITEM, i);
                if (isSel) fillRR(ir, 4.0f, ColorLerp(pal.navSelected, pal.navSelectedHover, ddHov));
                else if (ddHov > 0.004f) { D2D1_COLOR_F dhc = pal.navHover; dhc.a *= ddHov; fillRR(ir, 4.0f, dhc); }
                if (isSel) fillRR(D2D1::RectF(ir.left + 1.5f, ir.top + 8.0f, ir.left + 4.5f, ir.bottom - 8.0f), 1.5f, pal.accent);
                drawTxt(dropdown.items[i], D2D1::RectF(ir.left + 14.0f, ir.top, ir.right - 12.0f, ir.bottom), isSel ? tfBodyMed : tfBody, pal.textPrimary);
                iy += itemH;
            }
            rt->PopAxisAlignedClip();
        }

        if (rt->EndDraw() == D2DERR_RECREATE_TARGET) {
            ClearIconBitmaps();
            hubSurf.Release();
        } else {
            BitBlt(hdc, 0, 0, w, h, hubSurf.memDC, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
    }

    // -------------------------------------------------------------------------
    // MOUSE, SCROLLBAR DRAG & CONTROLS
    // -------------------------------------------------------------------------

    void UpdateSensFromX(float dipX) {
        float w = sensSliderRect.right - sensSliderRect.left;
        if (w <= 1.0f) return;
        float t = std::clamp((dipX - sensSliderRect.left) / w, 0.0f, 1.0f);
        int px = 3 + static_cast<int>(std::round(t * 17.0f));
        if (px != cfg.edgeSensitivityPx) { cfg.edgeSensitivityPx = px; SaveConfig(cfg); InvalidateDashboard(); }
    }

    void UpdateScrollFromThumbY(float dipY) {
        if (!activeSB.visible || activeSB.maxScroll <= 0.0f) return;
        float trackH = activeSB.track.bottom - activeSB.track.top;
        float thumbH = activeSB.thumb.bottom - activeSB.thumb.top;
        float usable = trackH - thumbH;
        if (usable <= 1.0f) return;
        float t = std::clamp((dipY - sbDragGrabOffset - activeSB.track.top) / usable, 0.0f, 1.0f);
        float target = t * activeSB.maxScroll;
        CurrentScrollTargetRef(activeSB.viewId) = target;
        StartAnim();
    }

    void OnMouseMove(float dipX, float dipY) {
        if (draggingSens) { UpdateSensFromX(dipX); return; }
        if (draggingSB)   { UpdateScrollFromThumbY(dipY); return; }

        if (dropdown.open) {
            int newHov = -1;
            if (PtInRectF(dropdown.menuRect, dipX, dipY)) {
                int idx = static_cast<int>((dipY - (dropdown.menuRect.top + 4.0f)) / 34.0f);
                if (idx >= 0 && idx < static_cast<int>(dropdown.items.size())) newHov = idx;
            }
            if (newHov != dropdown.hoverIdx) {
                dropdown.hoverIdx = newHov;
                if (newHov >= 0) {
                    long long k = MakeCtrlKey(CID_DD_ITEM, newHov);
                    if (hoverAnim.find(k) == hoverAnim.end()) hoverAnim[k] = 0.0f;
                }
                StartAnim();
            }
            return;
        }

        int newId = CID_NONE, newAux = -1;
        for (const auto& c : controls) {
            if (PtInRectF(c.rect, dipX, dipY)) { newId = c.id; newAux = c.aux; break; }
        }
        if (newId != hoverId || newAux != hoverAux) {
            hoverId = newId; hoverAux = newAux;
            if (newId != CID_NONE) {
                long long k = MakeCtrlKey(newId, newAux);
                if (hoverAnim.find(k) == hoverAnim.end()) hoverAnim[k] = 0.0f;
            }
            StartAnim();
        }
    }

    void OnLButtonDown(float dipX, float dipY) {
        if (hwndEdit && !PtInRectF(editingRect, dipX, dipY)) CloseInlineEdit(true);

        if (dropdown.open) {
            if (PtInRectF(dropdown.menuRect, dipX, dipY)) {
                int idx = static_cast<int>((dipY - (dropdown.menuRect.top + 4.0f)) / 34.0f);
                if (idx >= 0 && idx < static_cast<int>(dropdown.items.size())) {
                    pressedDropdownIdx = idx;
                    SetCapture(g_hwndHub);
                    return;
                }
            }
            dropdown.open = false; pressedDropdownIdx = -1;
            InvalidateDashboard();
            return;
        }

        pressedId = CID_NONE; pressedAux = -1;
        for (const auto& c : controls) {
            if (!PtInRectF(c.rect, dipX, dipY)) continue;
            if (c.id == CID_SET_SENS_SLIDER) {
                draggingSens = true; SetCapture(g_hwndHub); UpdateSensFromX(dipX); return;
            }
            if (c.id == CID_SCROLLBAR_THUMB && activeSB.visible) {
                draggingSB = true;
                sbDragGrabOffset = dipY - activeSB.thumb.top;
                SetCapture(g_hwndHub);
                StartAnim();
                return;
            }
            if (c.id == CID_SCROLLBAR_TRACK && activeSB.visible) {
                float thumbH = activeSB.thumb.bottom - activeSB.thumb.top;
                sbDragGrabOffset = thumbH * 0.5f;
                draggingSB = true;
                SetCapture(g_hwndHub);
                UpdateScrollFromThumbY(dipY);
                return;
            }
            pressedId = c.id; pressedAux = c.aux;
            SetCapture(g_hwndHub);
            StartAnim();
            InvalidateDashboard();
            return;
        }
        if (g_capturingKey.load()) {
            g_capturingKey.store(false); g_captureTarget.store(CAP_NONE);
            InvalidateDashboard();
        }
    }

    void OnLButtonUp(float dipX, float dipY, float dipH) {
        bool wasDrag = draggingSens || draggingSB;
        int pIdx = pressedDropdownIdx, pId = pressedId, pAux = pressedAux;

        draggingSens = false; draggingSB = false;
        pressedDropdownIdx = -1; pressedId = CID_NONE; pressedAux = -1;
        if (GetCapture() == g_hwndHub) ReleaseCapture();
        if (wasDrag) { StartAnim(); return; }

        if (dropdown.open && pIdx >= 0) {
            if (PtInRectF(dropdown.menuRect, dipX, dipY)) {
                int idx = static_cast<int>((dipY - (dropdown.menuRect.top + 4.0f)) / 34.0f);
                if (idx == pIdx && idx >= 0 && idx < static_cast<int>(dropdown.items.size())) {
                    ApplyDropdownSelection(idx); return;
                }
            }
            InvalidateDashboard();
            return;
        }

        if (pId == CID_NONE) return;
        const HitControl* matched = nullptr;
        for (const auto& c : controls) {
            if (PtInRectF(c.rect, dipX, dipY)) {
                if (c.id == pId && c.aux == pAux) matched = &c;
                break;
            }
        }
        StartAnim();
        if (!matched) { InvalidateDashboard(); return; }

        const HitControl c = *matched;
        bool isBindBtn = (c.id == CID_TASKBAR_CUSTOM_KEY || c.id == CID_BOSS_CFG_HIDE_KEY ||
                          c.id == CID_BOSS_CFG_UNHIDE_KEY || c.id == CID_SET_DASH_HOTKEY);
        if (!isBindBtn && g_capturingKey.load()) {
            g_capturingKey.store(false); g_captureTarget.store(CAP_NONE);
        }

        switch (c.id) {
            case CID_STATUS_PILL:
                cfg.paused = !cfg.paused; SaveConfig(cfg); InvalidateDashboard(); return;

            case CID_NAV_TAB:
                if (activePage != static_cast<PageId>(c.aux) || bossView != BVM_MAIN) {
                    activePage = static_cast<PageId>(c.aux);
                    bossView = BVM_MAIN;
                    bossScroll = bossScrollTarget = 0.0f;
                    TriggerPageTransition();
                }
                InvalidateDashboard(); return;

            case CID_GRID_ZONE:
                selectedZone = c.aux; InvalidateDashboard(); return;

            case CID_ZONE_ENABLE:
                cfg.zoneEnabled[selectedZone] = !cfg.zoneEnabled[selectedZone];
                if (cfg.zoneEnabled[selectedZone] && cfg.zonePreset[selectedZone] == WP_OFF) cfg.zonePreset[selectedZone] = WP_VOLUME;
                SaveConfig(cfg); InvalidateDashboard(); return;

            case CID_ZONE_PRESET_DD: {
                std::vector<std::wstring> items;
                for (int i = 0; i < WP_COUNT; ++i) items.push_back(GetWheelPresetName(i));
                OpenDropdown(CID_ZONE_PRESET_DD, c.rect, items, cfg.zonePreset[selectedZone], dipH);
                return;
            }
            case CID_TASKBAR_MID_DD: {
                std::vector<std::wstring> items;
                for (int i = 0; i < TM_COUNT; ++i) items.push_back(GetTaskbarMidName(i));
                OpenDropdown(CID_TASKBAR_MID_DD, c.rect, items, cfg.taskbarMidAction, dipH);
                return;
            }
            case CID_TASKBAR_CUSTOM_KEY:
                g_captureTarget.store(CAP_TASKBAR_CUSTOM); g_capturingKey.store(true); InvalidateDashboard(); return;

            // Boss Key Main
            case CID_BOSS_MUTE:  cfg.bossAutoMute = !cfg.bossAutoMute; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_BOSS_PAUSE: cfg.bossAutoPause = !cfg.bossAutoPause; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_BOSS_ADD_APP:
                ScanActiveApps(); appSearchQuery.clear(); bossPickerTab = 0;
                pickerScroll = pickerScrollTarget = 0.0f;
                pickerPillL = 3.0f + 18.0f;
                pickerPillR = 3.0f + 132.0f - 18.0f;
                pickerTabAnimT = 1.0f;
                bossView = BVM_PICK_APP; TriggerPageTransition(); InvalidateDashboard(); return;

            case CID_BOSS_RESTORE_ALL:
            case CID_SET_RESTORE_ALL:
                RestoreAllHiddenWindows(); return;

            case CID_BOSS_PRESET_TOGGLE:
                if (c.aux >= 0 && c.aux < static_cast<int>(cfg.bossPresets.size())) {
                    cfg.bossPresets[c.aux].enabled = !cfg.bossPresets[c.aux].enabled;
                    SaveConfig(cfg); InvalidateDashboard();
                }
                return;
            case CID_BOSS_PRESET_EDIT:
                if (c.aux >= 0 && c.aux < static_cast<int>(cfg.bossPresets.size())) {
                    editingPresetIdx = c.aux; draftPreset = cfg.bossPresets[c.aux];
                    bossScroll = bossScrollTarget = 0.0f;
                    bossView = BVM_CONFIG_PRESET; TriggerPageTransition(); InvalidateDashboard();
                }
                return;
            case CID_BOSS_PRESET_DELETE:
                if (c.aux >= 0 && c.aux < static_cast<int>(cfg.bossPresets.size())) {
                    cfg.bossPresets.erase(cfg.bossPresets.begin() + c.aux);
                    SaveConfig(cfg); InvalidateDashboard();
                }
                return;

            // Picker
            case CID_BOSS_BREADCRUMB_MAIN:
            case CID_BOSS_PICK_BACK:
                bossScroll = bossScrollTarget = 0.0f;
                bossView = BVM_MAIN; TriggerPageTransition(); InvalidateDashboard(); return;
            case CID_BOSS_PICK_TAB_ACTIVE:
                if (bossPickerTab != 0) {
                    ScanActiveApps();
                    bossPickerTab = 0;
                    pickerTabDir = -1;
                    pickerTabAnimT = 0.0f;
                    pickerScroll = pickerScrollTarget = 0.0f;
                    StartAnim();
                    InvalidateDashboard();
                }
                return;
            case CID_BOSS_PICK_TAB_INSTALLED:
                if (bossPickerTab != 1) {
                    if (!installedScanned) { installedCandidates = EnumerateInstalledApps(); installedScanned = true; }
                    bossPickerTab = 1;
                    pickerTabDir = 1;
                    pickerTabAnimT = 0.0f;
                    pickerScroll = pickerScrollTarget = 0.0f;
                    StartAnim();
                    InvalidateDashboard();
                }
                return;
            case CID_BOSS_PICK_CUSTOM_EXE: BrowseCustomExe(); return;
            case CID_BOSS_PICK_SEARCH: OpenInlineEdit(0, EDIT_APP_SEARCH, c.rect); return;
            case CID_BOSS_PICK_SEARCH_CLEAR:
                CloseInlineEdit(false); appSearchQuery.clear(); pickerScroll = pickerScrollTarget = 0.0f; InvalidateDashboard(); return;
            case CID_BOSS_PICK_ITEM: {
                auto filtered = GetFilteredCandidates();
                if (c.aux >= 0 && c.aux < static_cast<int>(filtered.size()))
                    StartPresetConfig(filtered[c.aux].exeName, filtered[c.aux].displayName, filtered[c.aux].exePath);
                return;
            }

            // Config Preset
            case CID_BOSS_CFG_BACK:
                bossScroll = bossScrollTarget = 0.0f;
                bossView = (editingPresetIdx >= 0) ? BVM_MAIN : BVM_PICK_APP;
                TriggerPageTransition(); InvalidateDashboard(); return;
            case CID_BOSS_CFG_NAME: OpenInlineEdit(0, EDIT_BOSS_NAME, c.rect); return;
            case CID_BOSS_CFG_HIDE_KEY:     g_captureTarget.store(CAP_BOSS_HIDE);     g_capturingKey.store(true); InvalidateDashboard(); return;
            case CID_BOSS_CFG_HIDE_CLEAR:   draftPreset.hideKeyVk = 0; draftPreset.hideKeyMods = 0; InvalidateDashboard(); return;
            case CID_BOSS_CFG_UNHIDE_KEY:   g_captureTarget.store(CAP_BOSS_UNHIDE);   g_capturingKey.store(true); InvalidateDashboard(); return;
            case CID_BOSS_CFG_UNHIDE_CLEAR: draftPreset.unhideKeyVk = 0; draftPreset.unhideKeyMods = 0; InvalidateDashboard(); return;
            case CID_BOSS_CFG_NUMLOCK_DD:
                OpenDropdown(CID_BOSS_CFG_NUMLOCK_DD, c.rect,
                             {L"Any NumLock state", L"Require NumLock OFF", L"Require NumLock ON"},
                             draftPreset.numLockRule, dipH);
                return;
            case CID_BOSS_CFG_SUBMIT:
                if (!draftPreset.exeName.empty()) {
                    if (editingPresetIdx >= 0 && editingPresetIdx < static_cast<int>(cfg.bossPresets.size()))
                        cfg.bossPresets[editingPresetIdx] = draftPreset;
                    else
                        cfg.bossPresets.push_back(draftPreset);
                    SaveConfig(cfg);
                }
                editingPresetIdx = -1; bossScroll = bossScrollTarget = 0.0f;
                bossView = BVM_MAIN; TriggerPageTransition(); InvalidateDashboard(); return;
            case CID_BOSS_CFG_CANCEL:
                editingPresetIdx = -1; bossScroll = bossScrollTarget = 0.0f;
                bossView = BVM_MAIN; TriggerPageTransition(); InvalidateDashboard(); return;

            // Phrase Replace
            case CID_PHRASE_ADD:
                if (cfg.phrases.size() < 64) {
                    cfg.phrases.push_back({true, L",,key", L"replacement"});
                    SaveConfig(cfg);
                    phraseScrollTarget = static_cast<float>(cfg.phrases.size()) * 48.0f;
                    StartAnim();
                    InvalidateDashboard();
                }
                return;
            case CID_PHRASE_TOGGLE:
                if (c.aux >= 0 && c.aux < static_cast<int>(cfg.phrases.size())) {
                    cfg.phrases[c.aux].enabled = !cfg.phrases[c.aux].enabled;
                    SaveConfig(cfg); InvalidateDashboard();
                }
                return;
            case CID_PHRASE_EDIT_IN:  OpenInlineEdit(c.aux, EDIT_PHRASE_IN, c.rect); return;
            case CID_PHRASE_EDIT_OUT: OpenInlineEdit(c.aux, EDIT_PHRASE_OUT, c.rect); return;
            case CID_PHRASE_DELETE:
                if (c.aux >= 0 && c.aux < static_cast<int>(cfg.phrases.size())) {
                    cfg.phrases.erase(cfg.phrases.begin() + c.aux);
                    SaveConfig(cfg); InvalidateDashboard();
                }
                return;

            // Settings
            case CID_SET_ALT_OPACITY: cfg.enableAltScrollOpacity = !cfg.enableAltScrollOpacity; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_SET_SCROLL_PIN:  cfg.enableScrollLockPin = !cfg.enableScrollLockPin; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_SET_FPS_SAFE:    cfg.fpsSafeMode = !cfg.fpsSafeMode; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_SET_PHRASES_EN:  cfg.enablePhrases = !cfg.enablePhrases; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_SET_TOASTS:      cfg.showHudToasts = !cfg.showHudToasts; SaveConfig(cfg); InvalidateDashboard(); return;
            case CID_SET_THEME_DD:
                OpenDropdown(CID_SET_THEME_DD, c.rect, {L"System (Auto)", L"Dark", L"Light"}, cfg.themeMode, dipH);
                return;
            case CID_SET_OPEN_CFG:
                ShellExecuteW(nullptr, L"open", GetConfigDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                return;
            case CID_SET_DASH_HOTKEY:
                g_captureTarget.store(CAP_DASH_HOTKEY); g_capturingKey.store(true); InvalidateDashboard(); return;
        }
    }

    // -------------------------------------------------------------------------
    // WINDOW PROCEDURES (Single Authentic Native Windows 11 Title Bar!)
    // -------------------------------------------------------------------------

    static LRESULT CALLBACK HubWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        PowerHubApp* app = s_inst;
        if (!app) return DefWindowProcW(hwnd, msg, wp, lp);

        switch (msg) {
            case WM_GETMINMAXINFO: {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
                mmi->ptMinTrackSize.x = static_cast<LONG>(std::round(kMinW * app->dpi / 96.0f));
                mmi->ptMinTrackSize.y = static_cast<LONG>(std::round(kMinH * app->dpi / 96.0f));
                return 0;
            }
            case WM_DPICHANGED: {
                app->CloseInlineEdit(true);
                app->dpi = std::max(96.0f, static_cast<float>(HIWORD(wp)));
                app->EnsureEditFont();
                auto* r = reinterpret_cast<RECT*>(lp);
                SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
                app->InvalidateDashboard();
                return 0;
            }
            case WM_SIZE:
                app->dropdown.open = false;
                app->CloseInlineEdit(true);
                app->InvalidateDashboard();
                return 0;
            case WM_CLOSE:
                app->CloseInlineEdit(true);
                app->dropdown.open = false;
                g_capturingKey.store(false);
                g_captureTarget.store(CAP_NONE);
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            case WM_PAINT: app->PaintDashboard(hwnd); return 0;
            case WM_ERASEBKGND: return 1;

            case WM_KEYDOWN:
                if (app->dropdown.open) {
                    if (wp == VK_ESCAPE) { app->dropdown.open = false; app->InvalidateDashboard(); return 0; }
                    if (wp == VK_UP) {
                        app->dropdown.hoverIdx = std::max(0, app->dropdown.hoverIdx - 1);
                        app->dropdown.selectedIdx = app->dropdown.hoverIdx; app->StartAnim(); return 0;
                    }
                    if (wp == VK_DOWN) {
                        app->dropdown.hoverIdx = std::min(static_cast<int>(app->dropdown.items.size()) - 1, app->dropdown.hoverIdx + 1);
                        app->dropdown.selectedIdx = app->dropdown.hoverIdx; app->StartAnim(); return 0;
                    }
                    if (wp == VK_RETURN) {
                        app->ApplyDropdownSelection(app->dropdown.hoverIdx >= 0 ? app->dropdown.hoverIdx : app->dropdown.selectedIdx);
                        return 0;
                    }
                } else if (wp == VK_ESCAPE) {
                    if (g_capturingKey.load()) {
                        g_capturingKey.store(false); g_captureTarget.store(CAP_NONE); app->InvalidateDashboard();
                    } else if (app->activePage == PAGE_BOSS && app->bossView != BVM_MAIN) {
                        app->bossView = (app->bossView == BVM_CONFIG_PRESET && app->editingPresetIdx < 0) ? BVM_PICK_APP : BVM_MAIN;
                        app->TriggerPageTransition(); app->InvalidateDashboard();
                    } else {
                        PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    }
                    return 0;
                }
                break;

            case WM_MOUSEMOVE: {
                if (!app->trackingMouse) {
                    TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&tme); app->trackingMouse = true;
                }
                app->OnMouseMove(static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / app->dpi,
                                 static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / app->dpi);
                return 0;
            }
            case WM_MOUSELEAVE:
                app->trackingMouse = false;
                if (app->hoverId != CID_NONE || app->dropdown.hoverIdx != -1) {
                    app->hoverId = CID_NONE; app->hoverAux = -1; app->dropdown.hoverIdx = -1; app->StartAnim();
                }
                return 0;
            case WM_LBUTTONDOWN:
                app->OnLButtonDown(static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / app->dpi,
                                   static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / app->dpi);
                return 0;
            case WM_LBUTTONUP: {
                float dipW = 0.0f, dipH = 0.0f;
                app->GetClientDipSize(hwnd, dipW, dipH);
                app->OnLButtonUp(static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / app->dpi,
                                 static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / app->dpi, dipH);
                return 0;
            }
            case WM_CAPTURECHANGED:
                app->draggingSens = false; app->draggingSB = false;
                app->pressedId = CID_NONE; app->pressedAux = -1; app->pressedDropdownIdx = -1;
                app->StartAnim();
                return 0;
            case WM_TIMER:
                if (wp == kTimerAnim) app->StepAnim();
                return 0;

            case WM_MOUSEWHEEL: {
                // Smooth proportional wheel scrolling (supports precision touchpads & notched wheels!)
                float notches = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / 120.0f;
                float pxDelta = -notches * 92.0f;
                if (app->activePage == PAGE_BOSS) {
                    app->bossScrollTarget += pxDelta;
                    app->pickerScrollTarget += pxDelta;
                    app->StartAnim();
                } else if (app->activePage == PAGE_PHRASE) {
                    app->CloseInlineEdit(true);
                    app->phraseScrollTarget += pxDelta;
                    app->StartAnim();
                } else if (app->activePage == PAGE_SETTINGS) {
                    app->dropdown.open = false;
                    app->settingsScrollTarget += pxDelta;
                    app->StartAnim();
                }
                return 0;
            }

            case WM_CTLCOLOREDIT: {
                HDC hdcEdit = reinterpret_cast<HDC>(wp);
                const WinUI3Palette& pal = app->GetPalette();
                SetTextColor(hdcEdit, pal.editTextRef);
                SetBkColor(hdcEdit, pal.editBgRef);
                return reinterpret_cast<LRESULT>(app->hEditBrush);
            }
            case WM_COMMAND:
                if (LOWORD(wp) == kEditCtrlId) {
                    if (HIWORD(wp) == EN_CHANGE && app->editingCol == EDIT_APP_SEARCH && app->hwndEdit) {
                        wchar_t buf[256] = {};
                        GetWindowTextW(app->hwndEdit, buf, ARRAYSIZE(buf));
                        app->appSearchQuery = buf;
                        app->pickerScroll = app->pickerScrollTarget = 0.0f;
                        app->InvalidateDashboard();
                    } else if (HIWORD(wp) == EN_KILLFOCUS) {
                        app->CloseInlineEdit(true);
                    }
                }
                return 0;

            case WM_SETTINGCHANGE:
            case WM_DWMCOLORIZATIONCOLORCHANGED:
                app->ApplyDwmStyle(hwnd, 0); app->InvalidateDashboard(); return 0;

            case kMsgToggleHub:     app->ToggleDashboard(); return 0;
            case kMsgReloadModCfg:  app->SyncWindhawkHotkeyIfUpdated(); app->InvalidateDashboard(); return 0;
            case kMsgBossKeyEvent:  app->HandleBossKeyEvent(static_cast<int>(wp & 0xFFFF), static_cast<int>((wp >> 16) & 0xFF)); return 0;
            case kMsgKeyCaptured: {
                int vk = static_cast<int>(wp & 0xFFFF);
                int mods = static_cast<int>((wp >> 16) & 0xFF);
                int target = static_cast<int>(lp);
                if (vk != VK_ESCAPE) {
                    int m = IsMouseBindVk(vk) ? 0 : mods;
                    if (target == CAP_BOSS_HIDE)          { app->draftPreset.hideKeyVk = vk;      app->draftPreset.hideKeyMods = m; }
                    else if (target == CAP_BOSS_UNHIDE)   { app->draftPreset.unhideKeyVk = vk;    app->draftPreset.unhideKeyMods = m; }
                    else if (target == CAP_TASKBAR_CUSTOM){ app->cfg.taskbarCustomVk = vk; app->cfg.taskbarCustomMods = mods; SaveConfig(app->cfg); }
                    else if (target == CAP_DASH_HOTKEY)   { app->cfg.dashHotkeyVk = vk;    app->cfg.dashHotkeyMods = mods;    SaveConfig(cfgCopy(app->cfg)); }
                }
                app->InvalidateDashboard();
                return 0;
            }
            case kMsgEdgeWheel:     app->ExecuteEdgeWheel(static_cast<int>(wp), lp != 0); return 0;
            case kMsgTaskbarMid:    app->ExecuteTaskbarMiddleClick(); return 0;
            case kMsgOpacityStep:   app->StepWindowOpacity(reinterpret_cast<HWND>(wp), static_cast<int>(lp)); return 0;
            case kMsgScrollLockPin: app->ToggleAlwaysOnTop(reinterpret_cast<HWND>(wp)); return 0;
            case kMsgExpandPhrase:  app->ExpandPendingPhrase(static_cast<int>(wp)); return 0;
            case kMsgShutdown:      DestroyWindow(hwnd); PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static const HubConfig& cfgCopy(const HubConfig& c) { return c; }

    static LRESULT CALLBACK ToastWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        PowerHubApp* app = s_inst;
        if (!app) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
            case WM_PAINT: app->PaintToast(hwnd); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_TIMER: if (wp == kTimerToast) { KillTimer(hwnd, kTimerToast); ShowWindow(hwnd, SW_HIDE); } return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    // -------------------------------------------------------------------------
    // LOW-LEVEL HOOKS (Zero heap allocations on hot paths!)
    // -------------------------------------------------------------------------

    static int GetCurrentMods() {
        int mods = 0;
        if (GetAsyncKeyState(VK_CONTROL) & 0x8000) mods |= kModCtrl;
        if (GetAsyncKeyState(VK_SHIFT)   & 0x8000) mods |= kModShift;
        if (GetAsyncKeyState(VK_MENU)    & 0x8000) mods |= kModAlt;
        if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) mods |= kModWin;
        return mods;
    }

    static bool ShouldConsumeBossKey(const HubConfig& snap, int vk, int mods) {
        if (vk == 0) return false;
        bool numLockOn = (GetKeyState(VK_NUMLOCK) & 1) != 0;
        std::set<std::wstring> hiddenCopy;
        bool checkedHidden = false;

        for (const auto& p : snap.bossPresets) {
            if (!p.enabled) continue;
            bool matchHide   = MatchesBind(p.hideKeyVk, p.hideKeyMods, vk, mods);
            bool matchUnhide = MatchesBind(p.unhideKeyVk, p.unhideKeyMods, vk, mods);
            if (!matchHide && !matchUnhide) continue;
            if (matchHide) return true;
            if (matchUnhide && NumLockAllows(p.numLockRule, numLockOn)) {
                if (!checkedHidden) {
                    std::lock_guard<std::mutex> lock(g_hiddenMirrorMutex);
                    hiddenCopy = g_hiddenExeMirror;
                    checkedHidden = true;
                }
                if (hiddenCopy.count(p.exeName) > 0) return true;
            }
        }
        return false;
    }

    static LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wp, LPARAM lp) {
        static bool s_keyDown[256] = {};
        if (code == HC_ACTION) {
            auto* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);
            if (kb->flags & LLKHF_INJECTED) return CallNextHookEx(nullptr, code, wp, lp);
            if (g_keyDownReset.exchange(false)) std::fill(std::begin(s_keyDown), std::end(s_keyDown), false);

            int vk = static_cast<int>(kb->vkCode);
            if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
                if (vk >= 0 && vk < 256) s_keyDown[vk] = false;
                return CallNextHookEx(nullptr, code, wp, lp);
            }
            if (wp != WM_KEYDOWN && wp != WM_SYSKEYDOWN) return CallNextHookEx(nullptr, code, wp, lp);

            bool isRepeat = (vk >= 0 && vk < 256) ? s_keyDown[vk] : false;
            if (vk >= 0 && vk < 256) s_keyDown[vk] = true;

            if (g_capturingKey.load()) {
                if (vk != VK_LSHIFT && vk != VK_RSHIFT && vk != VK_LCONTROL &&
                    vk != VK_RCONTROL && vk != VK_LMENU && vk != VK_RMENU &&
                    vk != VK_LWIN && vk != VK_RWIN) {
                    if (isRepeat) return 1;
                    int target = g_captureTarget.load();
                    int mods = GetCurrentMods();
                    g_capturingKey.store(false); g_captureTarget.store(CAP_NONE);
                    WPARAM packed = static_cast<WPARAM>((mods << 16) | (vk & 0xFFFF));
                    if (g_hwndHub) PostMessageW(g_hwndHub, kMsgKeyCaptured, packed, static_cast<LPARAM>(target));
                    return 1;
                }
            }

            auto snap = GetHookConfigSnapshot();
            if (!snap) return CallNextHookEx(nullptr, code, wp, lp);

            int curMods = GetCurrentMods();
            if (snap->dashHotkeyVk != 0 && vk == snap->dashHotkeyVk && curMods == snap->dashHotkeyMods) {
                if (!isRepeat && g_hwndHub) PostMessageW(g_hwndHub, kMsgToggleHub, 0, 0);
                return 1;
            }
            if (snap->paused) return CallNextHookEx(nullptr, code, wp, lp);

            // Per-app Boss Key (respects NumLock safety)
            if (ShouldConsumeBossKey(*snap, vk, curMods)) {
                if (!isRepeat && g_hwndHub) {
                    WPARAM packed = static_cast<WPARAM>((curMods << 16) | (vk & 0xFFFF));
                    PostMessageW(g_hwndHub, kMsgBossKeyEvent, packed, 0);
                }
                return 1;
            }

            if (snap->enableScrollLockPin && vk == VK_SCROLL) {
                if (!isRepeat) {
                    HWND fg = GetForegroundWindow();
                    if (g_hwndHub && fg) PostMessageW(g_hwndHub, kMsgScrollLockPin, reinterpret_cast<WPARAM>(fg), 0);
                }
                return 1;
            }

            bool ctrl = (curMods & kModCtrl) != 0, alt = (curMods & kModAlt) != 0, win = (curMods & kModWin) != 0;
            if (snap->enablePhrases && !snap->phrases.empty() && !ctrl && !alt && !win) {
                if (g_clearTypedBuf.exchange(false)) g_typedBuffer.clear();
                if (vk == VK_BACK) { if (!g_typedBuffer.empty()) g_typedBuffer.pop_back(); }
                else if (vk == VK_RETURN || vk == VK_TAB || vk == VK_ESCAPE) g_typedBuffer.clear();
                else {
                    BYTE ks[256] = {};
                    if (curMods & kModShift) ks[VK_SHIFT] = 0x80;
                    if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 0x01;
                    wchar_t chBuf[4] = {};
                    if (ToUnicode(static_cast<UINT>(vk), kb->scanCode, ks, chBuf, 4, 0x4) == 1 && chBuf[0] >= 32) {
                        g_typedBuffer.push_back(chBuf[0]);
                        if (g_typedBuffer.size() > 32) g_typedBuffer.erase(0, g_typedBuffer.size() - 32);
                        for (size_t i = 0; i < snap->phrases.size(); ++i) {
                            const auto& p = snap->phrases[i];
                            if (!p.enabled || p.input.empty()) continue;
                            if (g_typedBuffer.size() >= p.input.size() &&
                                g_typedBuffer.compare(g_typedBuffer.size() - p.input.size(), p.input.size(), p.input) == 0) {
                                g_typedBuffer.clear();
                                if (g_hwndHub) PostMessageW(g_hwndHub, kMsgExpandPhrase, static_cast<WPARAM>(i), 0);
                                break;
                            }
                        }
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    static LRESULT CALLBACK LowLevelMouseProc(int code, WPARAM wp, LPARAM lp) {
        if (code != HC_ACTION ||
            (wp != WM_LBUTTONDOWN && wp != WM_RBUTTONDOWN &&
             wp != WM_MBUTTONDOWN && wp != WM_XBUTTONDOWN && wp != WM_MOUSEWHEEL)) {
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        auto* ms = reinterpret_cast<MSLLHOOKSTRUCT*>(lp);
        if (ms->flags & LLMHF_INJECTED) return CallNextHookEx(nullptr, code, wp, lp);
        if (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN) {
            g_clearTypedBuf.store(true);
            return CallNextHookEx(nullptr, code, wp, lp);
        }

        if (g_capturingKey.load()) {
            int tgt = g_captureTarget.load();
            if (tgt == CAP_BOSS_HIDE || tgt == CAP_BOSS_UNHIDE) {
                int capVk = 0;
                if (wp == WM_MBUTTONDOWN) capVk = kVkMouseMid;
                else if (wp == WM_XBUTTONDOWN) {
                    WORD xb = HIWORD(ms->mouseData);
                    if (xb == XBUTTON1) capVk = kVkMouseX1;
                    else if (xb == XBUTTON2) capVk = kVkMouseX2;
                }
                if (capVk != 0) {
                    g_capturingKey.store(false); g_captureTarget.store(CAP_NONE);
                    if (g_hwndHub) PostMessageW(g_hwndHub, kMsgKeyCaptured, static_cast<WPARAM>(capVk), static_cast<LPARAM>(tgt));
                    return 1;
                }
            }
        }

        auto snap = GetHookConfigSnapshot();
        if (!snap || snap->paused) return CallNextHookEx(nullptr, code, wp, lp);

        if (wp == WM_XBUTTONDOWN) {
            WORD xb = HIWORD(ms->mouseData);
            int mvk = (xb == XBUTTON1) ? kVkMouseX1 : (xb == XBUTTON2 ? kVkMouseX2 : 0);
            if (ShouldConsumeBossKey(*snap, mvk, 0)) {
                if (g_hwndHub) PostMessageW(g_hwndHub, kMsgBossKeyEvent, static_cast<WPARAM>(mvk), 0);
                return 1;
            }
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        if (wp == WM_MBUTTONDOWN) {
            if (ShouldConsumeBossKey(*snap, kVkMouseMid, 0)) {
                if (g_hwndHub) PostMessageW(g_hwndHub, kMsgBossKeyEvent, static_cast<WPARAM>(kVkMouseMid), 0);
                return 1;
            }
            if (snap->taskbarMidAction != TM_OFF) {
                HWND hw = WindowFromPoint(ms->pt);
                HWND root = hw ? GetAncestor(hw, GA_ROOT) : nullptr;
                wchar_t cls[64] = {};
                if (root && GetClassNameW(root, cls, ARRAYSIZE(cls)) > 0 &&
                    (wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0)) {
                    if (g_hwndHub) PostMessageW(g_hwndHub, kMsgTaskbarMid, 0, 0);
                    return 1;
                }
            }
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        if (wp == WM_MOUSEWHEEL) {
            int delta = static_cast<short>(HIWORD(ms->mouseData));
            bool wheelUp = (delta > 0);
            if (snap->enableAltScrollOpacity && (GetAsyncKeyState(VK_MENU) & 0x8000) != 0) {
                HWND hw = WindowFromPoint(ms->pt);
                if (g_hwndHub && hw) {
                    PostMessageW(g_hwndHub, kMsgOpacityStep, reinterpret_cast<WPARAM>(hw), static_cast<LPARAM>(wheelUp ? 5 : -5));
                    return 1;
                }
            }
            if (!snap->fpsSafeMode || !IsCursorHiddenForFPS()) {
                HMONITOR hMon = MonitorFromPoint(ms->pt, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{}; mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hMon, &mi)) {
                    const RECT& mr = mi.rcMonitor;
                    int bw = snap->edgeSensitivityPx, corner = std::max(bw * 3, 24);
                    int x = ms->pt.x, y = ms->pt.y;
                    bool atLeft = (x <= mr.left + bw), atRight = (x >= mr.right - 1 - bw);
                    bool atTop = (y <= mr.top + bw), atBottom = (y >= mr.bottom - 1 - bw);
                    auto isActive = [&](int z) { return z >= 0 && snap->zoneEnabled[z] && snap->zonePreset[z] != WP_OFF; };
                    int zone = -1;
                    if ((atTop && x <= mr.left + corner) || (atLeft && y <= mr.top + corner)) { if (isActive(ZONE_TOP_LEFT)) zone = ZONE_TOP_LEFT; }
                    else if ((atTop && x >= mr.right - 1 - corner) || (atRight && y <= mr.top + corner)) { if (isActive(ZONE_TOP_RIGHT)) zone = ZONE_TOP_RIGHT; }
                    else if ((atBottom && x <= mr.left + corner) || (atLeft && y >= mr.bottom - 1 - corner)) { if (isActive(ZONE_BOT_LEFT)) zone = ZONE_BOT_LEFT; }
                    else if ((atBottom && x >= mr.right - 1 - corner) || (atRight && y >= mr.bottom - 1 - corner)) { if (isActive(ZONE_BOT_RIGHT)) zone = ZONE_BOT_RIGHT; }
                    if (zone < 0) {
                        if (atLeft && isActive(ZONE_LEFT_EDGE)) zone = ZONE_LEFT_EDGE;
                        else if (atRight && isActive(ZONE_RIGHT_EDGE)) zone = ZONE_RIGHT_EDGE;
                        else if (atTop && isActive(ZONE_TOP_EDGE)) zone = ZONE_TOP_EDGE;
                        else if (atBottom && isActive(ZONE_BOT_EDGE)) zone = ZONE_BOT_EDGE;
                    }
                    if (zone >= 0 && g_hwndHub) {
                        PostMessageW(g_hwndHub, kMsgEdgeWheel, static_cast<WPARAM>(zone), static_cast<LPARAM>(wheelUp ? 1 : 0));
                        return 1;
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }
};

PowerHubApp* PowerHubApp::s_inst = nullptr;

// =============================================================================
// UI THREAD
// =============================================================================

static DWORD WINAPI UiThreadProc(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    PowerHubApp app;
    PowerHubApp::s_inst = &app;
    LoadConfig(app.cfg);
    app.SyncWindhawkHotkeyIfUpdated();

    if (!app.InitGraphics()) {
        PowerHubApp::s_inst = nullptr;
        CoUninitialize();
        return 1;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    app.hAppIconBig   = CreatePowerHubIcon(app.d2dFactory, 64);
    app.hAppIconSmall = CreatePowerHubIcon(app.d2dFactory, 24);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc); wc.style = CS_DBLCLKS; wc.lpfnWndProc = PowerHubApp::HubWndProc;
    wc.hInstance = hInst; wc.hIcon = app.hAppIconBig; wc.hIconSm = app.hAppIconSmall;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = kHubClass;
    RegisterClassExW(&wc);

    WNDCLASSEXW twc{};
    twc.cbSize = sizeof(twc); twc.lpfnWndProc = PowerHubApp::ToastWndProc;
    twc.hInstance = hInst; twc.hCursor = LoadCursorW(nullptr, IDC_ARROW); twc.lpszClassName = kToastClass;
    RegisterClassExW(&twc);

    HDC scDC = GetDC(nullptr);
    app.dpi = std::max(96.0f, static_cast<float>(GetDeviceCaps(scDC, LOGPIXELSX)));
    ReleaseDC(nullptr, scDC);

    // 100% genuine single native Windows 11 title bar seamlessly merged with Mica Alt!
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT wr{0, 0, static_cast<LONG>(std::round(PowerHubApp::kDefaultW * app.dpi / 96.0f)),
            static_cast<LONG>(std::round(PowerHubApp::kDefaultH * app.dpi / 96.0f))};
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int winW = wr.right - wr.left, winH = wr.bottom - wr.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    g_hwndHub = CreateWindowExW(WS_EX_APPWINDOW, kHubClass, L"PowerHub", style,
                                sx, sy, winW, winH, nullptr, nullptr, hInst, nullptr);
    if (g_hwndHub) {
        SetStandaloneTaskbarAppId(g_hwndHub);
        if (app.hAppIconBig)   SendMessageW(g_hwndHub, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(app.hAppIconBig));
        if (app.hAppIconSmall) SendMessageW(g_hwndHub, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(app.hAppIconSmall));
        app.ApplyDwmStyle(g_hwndHub, 0);
        app.navPillTop = app.GetNavItemY(app.activePage) + 10.0f;
        app.navPillBot = app.GetNavItemY(app.activePage) + 26.0f;
    }

    g_hwndToast = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                  kToastClass, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hInst, nullptr);
    if (g_hwndToast) app.ApplyDwmStyle(g_hwndToast, 1);

    g_keyDownReset.store(true);
    app.kbHook    = SetWindowsHookExW(WH_KEYBOARD_LL, PowerHubApp::LowLevelKeyboardProc, nullptr, 0);
    app.mouseHook = SetWindowsHookExW(WH_MOUSE_LL, PowerHubApp::LowLevelMouseProc, nullptr, 0);

    MSG msg{};
    while (!g_stop.load() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_hwndToast && IsWindow(g_hwndToast)) { DestroyWindow(g_hwndToast); g_hwndToast = nullptr; }
    if (g_hwndHub && IsWindow(g_hwndHub))     { DestroyWindow(g_hwndHub);   g_hwndHub = nullptr; }

    app.Shutdown();
    PowerHubApp::s_inst = nullptr;

    UnregisterClassW(kToastClass, hInst);
    UnregisterClassW(kHubClass, hInst);
    CoUninitialize();
    return 0;
}

static void LoadWindhawkSettings() {
    ModSettings s;
    PCWSTR hk = Wh_GetStringSetting(L"dashboardHotkey");
    if (hk) {
        if (wcscmp(hk, L"Ctrl+Alt+P") == 0)       { s.dashHotkeyVk = 'P';      s.dashHotkeyMods = kModCtrl | kModAlt; }
        else if (wcscmp(hk, L"Alt+Space") == 0)   { s.dashHotkeyVk = VK_SPACE; s.dashHotkeyMods = kModAlt; }
        else if (wcscmp(hk, L"Win+Shift+P") == 0) { s.dashHotkeyVk = 'P';      s.dashHotkeyMods = kModWin | kModShift; }
        else                                      { s.dashHotkeyVk = 'S';      s.dashHotkeyMods = kModCtrl | kModAlt; }
    }
    Wh_FreeStringSetting(hk);

    {
        std::lock_guard<std::mutex> lock(g_modCfgMutex);
        static UINT64 s_rev = 0;
        s.revision = ++s_rev;
        g_modCfg = s;
    }
    if (g_hwndHub && IsWindow(g_hwndHub)) PostMessageW(g_hwndHub, kMsgReloadModCfg, 0, 0);
}

}  // namespace PowerHub

// =============================================================================
// WINDHAWK ENTRY POINTS
// =============================================================================

BOOL Wh_ModInit() {
    PowerHub::LoadWindhawkSettings();
    PowerHub::g_stop.store(false);
    PowerHub::g_uiThread = CreateThread(nullptr, 0, PowerHub::UiThreadProc, nullptr, 0, &PowerHub::g_uiThreadId);
    return PowerHub::g_uiThread != nullptr;
}

void Wh_ModSettingsChanged() {
    PowerHub::LoadWindhawkSettings();
}

void Wh_ModBeforeUninit() {
    PowerHub::g_stop.store(true);
    if (PowerHub::g_hwndHub && IsWindow(PowerHub::g_hwndHub)) {
        PostMessageW(PowerHub::g_hwndHub, PowerHub::kMsgShutdown, 0, 0);
    } else if (PowerHub::g_uiThreadId) {
        PostThreadMessageW(PowerHub::g_uiThreadId, WM_QUIT, 0, 0);
    }
    if (PowerHub::g_uiThread) {
        WaitForSingleObject(PowerHub::g_uiThread, 3000);
        CloseHandle(PowerHub::g_uiThread);
        PowerHub::g_uiThread = nullptr;
        PowerHub::g_uiThreadId = 0;
    }
}

void Wh_ModUninit() {
}
