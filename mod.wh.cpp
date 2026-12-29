// ==WindhawkMod==
// @id              monitor-window-icons
// @name            Monitor Window Icons
// @description     A frosted glass dock of window icons that glides in on the monitor the mouse enters
// @version         0.4
// @include         windhawk.exe
// @compilerOptions -luser32 -lgdi32 -lgdiplus -lshell32 -ldwmapi -lshcore
// ==/WindhawkMod==

// ==WindhawkModSettings==
/*
- animations: true
  $name: Animations
  $description: Turn the glide, fade and grow animations on or off.
- animationSpeed: 100
  $name: Animation speed (%)
  $description: 50 is twice as slow, 200 is twice as fast.
- animationStyle: smooth
  $name: Animation style
  $options:
  - smooth: Smooth glide
  - spring: Springy, a small overshoot
  - liquid: Liquid, a soft wobble at the end
- slideDistance: 60
  $name: Glide distance (pixels)
  $description: How far the dock travels from the screen edge. 0 means no glide.
- iconStartSize: 30
  $name: Icon start size (%)
  $description: Icons grow from this size to full size.
- iconDelay: 45
  $name: Delay between icons (milliseconds)
- stayTime: 2000
  $name: Time on screen (milliseconds)
- position: top
  $name: Position
  $options:
  - top: Top centre
  - bottom: Bottom centre
- triggerZone: whole
  $name: Trigger zone
  $description: Where the mouse must be on a monitor to show the dock. The zone is measured from the dock edge (top or bottom, see Position).
  $options:
  - whole: Whole monitor (as soon as the mouse enters the monitor)
  - half: Half of the monitor height (50%)
  - third: One third of the monitor height (33%)
  - quarter: One quarter of the monitor height (25%)
  - minimal: Minimal (only the very top 5% of the monitor height)
- iconSize: 36
  $name: Icon size (pixels)
- spacing: 10
  $name: Space between icons (pixels)
- cornerRadius: 16
  $name: Corner roundness (pixels)
- glassStyle: acrylic
  $name: Glass style
  $options:
  - acrylic: Frosted glass (acrylic)
  - blur: Plain blur
  - none: No blur, solid tint
- tintColor: 1C1C1E
  $name: Tint colour (hex, like 1C1C1E)
- tintStrength: 45
  $name: Tint strength (0 to 100)
  $description: Lower is more see-through.
- overallOpacity: 100
  $name: Overall opacity (20 to 100)
- showBorder: true
  $name: Thin light border
- openAnimation: true
  $name: Grow animation when you click an icon
  $description: The window grows out of its icon.
- openDuration: 320
  $name: Grow animation length (milliseconds)
- hoverZoom: 15
  $name: Icon zoom under the mouse (%)
- openStyle: stretch
  $name: Open animation style
  $options:
  - stretch: Stretched (the window bends out of its icon)
  - box: Box (the window grows flat out of its icon)
*/
// ==/WindhawkModSettings==

#include <windows.h>
#include <algorithm>
using std::min;
using std::max;
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <cmath>
#include <vector>

using namespace Gdiplus;

// ---------- settings ----------
struct Config {
    bool anim = true;
    int speed = 100;
    int style = 0;          // 0 smooth, 1 spring, 2 liquid
    int dist = 60;
    int iconStart = 30;
    int delay = 45;
    int stay = 2000;
    bool top = true;
    int zone = 0;           // NEW: 0 whole monitor, 1 half, 2 third, 3 quarter, 4 minimal
    int icon = 36;
    int pad = 10;
    int radius = 16;
    int glass = 0;          // 0 acrylic, 1 blur, 2 none
    BYTE tr = 28, tg = 28, tb = 30;
    int tint = 45;
    int opacity = 100;
    bool border = true;
    bool openAnim = true;
    int openDur = 320;
    int hoverZoom = 15;
    int openStyle = 0;
};
static Config cfg;

static void LoadSettings() {
    Config c;
    c.anim = Wh_GetIntSetting(L"animations") != 0;
    c.speed = std::clamp((int)Wh_GetIntSetting(L"animationSpeed"), 25, 400);
    c.dist = std::clamp((int)Wh_GetIntSetting(L"slideDistance"), 0, 300);
    c.iconStart = std::clamp((int)Wh_GetIntSetting(L"iconStartSize"), 0, 100);
    c.delay = std::clamp((int)Wh_GetIntSetting(L"iconDelay"), 0, 300);
    c.stay = std::clamp((int)Wh_GetIntSetting(L"stayTime"), 300, 20000);
    c.icon = std::clamp((int)Wh_GetIntSetting(L"iconSize"), 16, 96);
    c.pad = std::clamp((int)Wh_GetIntSetting(L"spacing"), 0, 40);
    c.radius = std::clamp((int)Wh_GetIntSetting(L"cornerRadius"), 0, 40);
    c.tint = std::clamp((int)Wh_GetIntSetting(L"tintStrength"), 0, 100);
    c.opacity = std::clamp((int)Wh_GetIntSetting(L"overallOpacity"), 20, 100);
    c.border = Wh_GetIntSetting(L"showBorder") != 0;
    c.openAnim = Wh_GetIntSetting(L"openAnimation") != 0;
    c.openDur = std::clamp((int)Wh_GetIntSetting(L"openDuration"), 80, 2000);
    c.hoverZoom = std::clamp((int)Wh_GetIntSetting(L"hoverZoom"), 0, 50);
    { PCWSTR os = Wh_GetStringSetting(L"openStyle"); c.openStyle = !wcscmp(os, L"box") ? 1 : 0; Wh_FreeStringSetting(os); }

    PCWSTR s = Wh_GetStringSetting(L"position");
    c.top = wcscmp(s, L"bottom") != 0;
    Wh_FreeStringSetting(s);

    // NEW: trigger zone
    s = Wh_GetStringSetting(L"triggerZone");
    c.zone = !wcscmp(s, L"half") ? 1 : (!wcscmp(s, L"third") ? 2 : (!wcscmp(s, L"quarter") ? 3 : (!wcscmp(s, L"minimal") ? 4 : 0)));
    Wh_FreeStringSetting(s);

    s = Wh_GetStringSetting(L"animationStyle");
    c.style = !wcscmp(s, L"spring") ? 1 : (!wcscmp(s, L"liquid") ? 2 : 0);
    Wh_FreeStringSetting(s);

    s = Wh_GetStringSetting(L"glassStyle");
    c.glass = !wcscmp(s, L"blur") ? 1 : (!wcscmp(s, L"none") ? 2 : 0);
    Wh_FreeStringSetting(s);

    s = Wh_GetStringSetting(L"tintColor");
    const wchar_t* hex = s;
    if (hex && *hex == L'#') hex++;
    unsigned long v = wcstoul(hex ? hex : L"1C1C1E", nullptr, 16);
    c.tr = (v >> 16) & 255; c.tg = (v >> 8) & 255; c.tb = v & 255;
    Wh_FreeStringSetting(s);

    cfg = c;
}

// ---------- glass ----------
struct ACCENT_POLICY { int state; int flags; DWORD color; int anim; };
struct WCAD { int attr; PVOID data; SIZE_T size; };
typedef BOOL (WINAPI *SetWCA_t)(HWND, WCAD*);

static void ApplyGlass(HWND w) {
    static SetWCA_t fn = (SetWCA_t)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
    if (!fn || true) { int bt = cfg.glass == 2 ? 1 : 3; DwmSetWindowAttribute(w, 38, &bt, sizeof(bt)); BOOL dk = TRUE; DwmSetWindowAttribute(w, 20, &dk, sizeof(dk)); MARGINS mg = { -1, -1, -1, -1 }; DwmExtendFrameIntoClientArea(w, &mg); return; }
    ACCENT_POLICY ap = {};
    if (cfg.glass == 0) {
        BYTE a = (BYTE)(cfg.tint * 255 / 100);
        ap.state = 4;
        ap.color = ((DWORD)a << 24) | ((DWORD)cfg.tb << 16) | ((DWORD)cfg.tg << 8) | cfg.tr;
    } else if (cfg.glass == 1) {
        ap.state = 3;
    }
    WCAD d = { 19, &ap, sizeof(ap) };
    fn(w, &d);
}
// ---------- state ----------
static HANDLE g_thread;
static HWND g_bar, g_back, g_ov;
static volatile bool g_quit;
static HMONITOR g_mon;
static std::vector<Bitmap*> g_icons;
static std::vector<HWND> g_wins;
static std::vector<double> g_hov;
static int g_hi = -1;
static bool g_suppress, g_inside;
static int g_aphase;
static HTHUMBNAIL g_th;
static Bitmap* g_warp;
static HBITMAP g_warpDib;
static HWND g_ov2;
static int g_sx, g_sy, g_sw, g_sh;
static HWND g_warpWin;
static RECT g_warpRect;
static HWND g_target;
static RECT g_from, g_to;
static ULONGLONG g_at0;
static bool g_active;
static ULONGLONG g_t0;
static RECT g_mrc;
static double g_scale = 1.0;
static int g_w, g_h, g_x, g_y;
static bool g_wasInZone;
static bool g_zoneArmed = true;   // NEW: the dock may show again only after the mouse visits another monitor
static HMONITOR g_lastMonSeen;   // NEW: was the mouse inside the trigger zone on the last tick

static double Clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// the three easing curves, t goes from 0 to 1
static double Ease(double t) {
    t = Clamp01(t);
    if (t <= 0 || t >= 1) return t;
    if (cfg.style == 1) {
        const double c1 = 1.3, c3 = c1 + 1;
        double u = t - 1;
        return 1 + c3 * u * u * u + c1 * u * u;
    }
    if (cfg.style == 2) {
        const double c4 = 2.0943951;
        return std::pow(2.0, -9 * t) * std::sin((t * 9 - 0.75) * c4) + 1;
    }
    double u = 1 - t;
    return 1 - u * u * u;
}

static Bitmap* IconBitmap(HICON h, bool destroy) {
    Bitmap* src = Bitmap::FromHICON(h); Bitmap* b = nullptr; if (src) { UINT bw = src->GetWidth(), bh = src->GetHeight(); b = new Bitmap(bw, bh, PixelFormat32bppPARGB); Graphics gg(b); gg.SetCompositingMode(CompositingModeSourceCopy); gg.DrawImage(src, 0, 0, bw, bh); delete src; }
    if (destroy) DestroyIcon(h);
    return b;
}

static Bitmap* BitmapFor(HWND w) {
    wchar_t cls[64]; GetClassNameW(w, cls, 64);
    if (wcscmp(cls, L"ApplicationFrameWindow") != 0) {
        DWORD pid; GetWindowThreadProcessId(w, &pid);
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (p) {
            wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
            BOOL ok = QueryFullProcessImageNameW(p, 0, path, &n);
            CloseHandle(p);
            if (ok) {
                HICON big = nullptr; UINT id = 0;
                if (PrivateExtractIconsW(path, 0, 128, 128, &big, &id, 1, 0) > 0 && big)
                    return IconBitmap(big, true);
            }
        }
    }
    DWORD_PTR r = 0;
    if (SendMessageTimeoutW(w, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG, 50, &r) && r)
        return IconBitmap((HICON)r, false);
    HICON h = (HICON)GetClassLongPtrW(w, GCLP_HICON);
    if (!h) h = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    return IconBitmap(h, false);
}

static bool Wanted(HWND w, HMONITOR mon) {
    if (w == g_bar || w == g_back || w == g_ov || !IsWindowVisible(w)) return false;
    if (GetWindowTextLengthW(w) == 0) return false;
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return false;
    if (GetWindow(w, GW_OWNER) && !(ex & WS_EX_APPWINDOW)) return false;
    int cloaked = 0;
    DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return false;
    wchar_t cls[64]; GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return false;
    return MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST) == mon;
}

static BOOL CALLBACK EnumProc(HWND w, LPARAM) {
    if (Wanted(w, g_mon)) {
        Bitmap* b = BitmapFor(w);
        if (b) { g_icons.push_back(b); g_wins.push_back(w); }
    }
    return TRUE;
}

static void ClearIcons() {
    for (Bitmap* b : g_icons) delete b;
    g_icons.clear(); g_wins.clear();
}

static void HideAll() {
    ShowWindow(g_bar, SW_HIDE);
    ShowWindow(g_back, SW_HIDE);
    g_active = false;
}

// ---------- click and open animation ----------
static int HitIndex(POINT pt) {
    if (pt.y < g_y || pt.y > g_y + g_h) return -1;
    double lx = (pt.x - g_x) / g_scale - cfg.pad;
    if (lx < 0) return -1;
    int i = (int)(lx / (cfg.icon + cfg.pad));
    return i < (int)g_icons.size() ? i : -1;
}

static void Activate(HWND w) {
    if (!IsWindow(w)) return;
    if (IsIconic(w)) {
        BOOL off = TRUE;
        DwmSetWindowAttribute(w, 3, &off, sizeof(off));
        ShowWindow(w, SW_RESTORE);
        off = FALSE;
        DwmSetWindowAttribute(w, 3, &off, sizeof(off));
    }
    DWORD ct = GetCurrentThreadId();
    DWORD ft = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    if (ft && ft != ct) AttachThreadInput(ct, ft, TRUE);
    BringWindowToTop(w);
    SetForegroundWindow(w);
    if (ft && ft != ct) AttachThreadInput(ct, ft, FALSE);
}

// a minimized window is restored while fully invisible, so we can photograph it
static HWND g_hidWin;
static bool g_hidAdded;
static COLORREF g_hidKey;
static BYTE g_hidAlpha;
static DWORD g_hidFlags;

static void PrepareMinimized(HWND w, RECT& to) {
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    g_hidAdded = !(ex & WS_EX_LAYERED);
    g_hidKey = 0; g_hidAlpha = 255; g_hidFlags = 0;
    if (!g_hidAdded) GetLayeredWindowAttributes(w, &g_hidKey, &g_hidAlpha, &g_hidFlags);
    else SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    SetLayeredWindowAttributes(w, 0, 0, LWA_ALPHA);
    g_hidWin = w;
    BOOL off = TRUE;
    DwmSetWindowAttribute(w, 3, &off, sizeof(off));
    ShowWindow(w, SW_RESTORE);
    off = FALSE;
    DwmSetWindowAttribute(w, 3, &off, sizeof(off));
    DwmFlush();
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &to, sizeof(to)))) GetWindowRect(w, &to);
}

static void UnhideTarget() {
    if (!g_hidWin) return;
    HWND w = g_hidWin;
    g_hidWin = nullptr;
    if (!IsWindow(w)) return;
    if (g_hidAdded) {
        SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
    } else {
        SetLayeredWindowAttributes(w, g_hidKey, g_hidAlpha, (BYTE)g_hidFlags);
    }
}

static void FreeWarp() {
    if (g_warp) { delete g_warp; g_warp = nullptr; } g_warpWin = nullptr;
    if (g_warpDib) { DeleteObject(g_warpDib); g_warpDib = nullptr; }
}

// photo cache: one early photo per window, taken when the mouse reaches its icon
static HWND g_preWin;
static HBITMAP g_preDib;
static Bitmap* g_preBmp;
static RECT g_preWr, g_preTo;
static bool g_preMin;
static ULONGLONG g_preTime;
static Bitmap* g_canvas;
static HBITMAP g_canvasDib;
static int g_canvasW, g_canvasH;

static void FreePre() {
    if (g_preBmp) { delete g_preBmp; g_preBmp = nullptr; }
    if (g_preDib) { DeleteObject(g_preDib); g_preDib = nullptr; }
    g_preWin = nullptr; g_preMin = false;
}
// take a picture of the window so we can bend it during the animation
static bool CaptureWindow(HWND w, RECT rc) {
    FreeWarp();
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw < 2 || ch < 2 || cw > 8192 || ch > 8192) return false;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC sdc = GetDC(nullptr);
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC mdc = CreateCompatibleDC(sdc);
    HGDIOBJ old = SelectObject(mdc, dib);
    BOOL ok = dib && bits && PrintWindow(w, mdc, 2);
    SelectObject(mdc, old);
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    if (!ok) { if (dib) DeleteObject(dib); return false; }
    DWORD* px = (DWORD*)bits;
    for (size_t i = 0; i < (size_t)cw * ch; i++) px[i] |= 0xFF000000;
    g_warpDib = dib;
    g_warp = new Bitmap(cw, ch, cw * 4, PixelFormat32bppPARGB, (BYTE*)bits); g_warpWin = w;
    return true;
}

// the window flies out of its icon: the four corners leave one after another, so the shape bends
static void RenderWarp(double p) {
    bool tl = cfg.top;
    double dl[4] = { tl ? 0.0 : 0.35, tl ? 0.12 : 0.47, tl ? 0.35 : 0.0, tl ? 0.47 : 0.12 };
    double fx[4] = { (double)g_to.left, (double)g_to.right, (double)g_to.left, (double)g_to.right };
    double fy[4] = { (double)g_to.top, (double)g_to.top, (double)g_to.bottom, (double)g_to.bottom };
    double ax[4] = { (double)g_from.left, (double)g_from.right, (double)g_from.left, (double)g_from.right };
    double ay[4] = { (double)g_from.top, (double)g_from.top, (double)g_from.bottom, (double)g_from.bottom };
    double X[4], Y[4];
    for (int i = 0; i < 4; i++) {
        double q = Clamp01((p - dl[i]) / (1 - dl[i]));
        double u = 1 - q, e = 1 - u * u * u;
        X[i] = ax[i] + (fx[i] - ax[i]) * e;
        Y[i] = ay[i] + (fy[i] - ay[i]) * e;
    }
    double mnx = std::min(std::min(X[0], X[1]), std::min(X[2], X[3]));
    double mxx = std::max(std::max(X[0], X[1]), std::max(X[2], X[3]));
    double mny = std::min(std::min(Y[0], Y[1]), std::min(Y[2], Y[3]));
    double mxy = std::max(std::max(Y[0], Y[1]), std::max(Y[2], Y[3]));
    int bx = (int)std::floor(mnx) - 1, by = (int)std::floor(mny) - 1;
    int bw = std::clamp((int)std::ceil(mxx) - bx + 2, 2, 8192);
    int bh = std::clamp((int)std::ceil(mxy) - by + 2, 2, 8192);

    // reuse one canvas and one DIB for the whole animation, so no big allocation per frame
    if (!g_canvas || g_canvasW < bw || g_canvasH < bh) {
        if (g_canvas) { delete g_canvas; g_canvas = nullptr; }
        if (g_canvasDib) { DeleteObject(g_canvasDib); g_canvasDib = nullptr; }
        g_canvasW = std::max(bw, (int)(g_to.right - g_to.left) + 8);
        g_canvasH = std::max(bh, (int)(g_to.bottom - g_to.top) + 8);
        BITMAPINFO cbi = {};
        cbi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        cbi.bmiHeader.biWidth = g_canvasW;
        cbi.bmiHeader.biHeight = -g_canvasH;
        cbi.bmiHeader.biPlanes = 1;
        cbi.bmiHeader.biBitCount = 32;
        cbi.bmiHeader.biCompression = BI_RGB;
        void* cbits = nullptr;
        HDC sdc0 = GetDC(nullptr);
        g_canvasDib = CreateDIBSection(sdc0, &cbi, DIB_RGB_COLORS, &cbits, nullptr, 0);
        ReleaseDC(nullptr, sdc0);
        g_canvas = new Bitmap(g_canvasW, g_canvasH, g_canvasW * 4, PixelFormat32bppPARGB, (BYTE*)cbits);
    }
    Bitmap& canvas = *g_canvas;
    {
        Graphics g(&canvas);
        g.SetClip(Rect(0, 0, bw, bh));
        g.SetCompositingMode(CompositingModeSourceCopy);
        g.Clear(Color(0, 0, 0, 0));
        g.SetCompositingMode(CompositingModeSourceOver);
        g.SetCompositingQuality(CompositingQualityHighSpeed);
        g.SetInterpolationMode(InterpolationModeBilinear);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        ImageAttributes ia;
        ia.SetWrapMode(WrapModeTileFlipXY);
        int N = std::clamp(g_sh / 5, 24, 120);
        for (int k = 0; k < N; k++) {
            double t0 = (double)k / N, t1 = (double)(k + 1) / N;
            PointF d[3] = {
                PointF((REAL)(X[0] + (X[2] - X[0]) * t0 - bx), (REAL)(Y[0] + (Y[2] - Y[0]) * t0 - by)),
                PointF((REAL)(X[1] + (X[3] - X[1]) * t0 - bx), (REAL)(Y[1] + (Y[3] - Y[1]) * t0 - by)),
                PointF((REAL)(X[0] + (X[2] - X[0]) * t1 - bx), (REAL)(Y[0] + (Y[2] - Y[0]) * t1 - by + 0.7)) };
            g.DrawImage(g_warp, d, 3, (REAL)g_sx, (REAL)(g_sy + g_sh * t0), (REAL)g_sw, (REAL)(g_sh * (t1 - t0) + 1), UnitPixel, &ia);
        }
    }

    GdiFlush();
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, g_canvasDib);
    POINT pos = { bx, by };
    SIZE size = { bw, bh };
    POINT src = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)(255 * Clamp01(0.25 + p * 2.5)), AC_SRC_ALPHA };
    UpdateLayeredWindow(g_ov2, screen, &pos, &size, mem, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

static void FreeCanvas() {
    if (g_canvas) { delete g_canvas; g_canvas = nullptr; }
    if (g_canvasDib) { DeleteObject(g_canvasDib); g_canvasDib = nullptr; }
    g_canvasW = g_canvasH = 0;
}

// when the mouse reaches an icon, photograph that window now, so the click has no delay
static void PreCapture(HWND w) {
    if (!cfg.openAnim || cfg.openStyle != 0 || !g_ov2 || !IsWindow(w)) return;
    if (g_preWin == w && GetTickCount64() - g_preTime < 4000) return;
    if (g_aphase) return;
    FreePre();
    RECT to = {}, wr = {};
    bool mn = IsIconic(w) != FALSE;
    if (mn) {
        // restore fully invisible for a moment, photograph, then minimize again with no animation
        WINDOWPLACEMENT wp = { sizeof(wp) };
        GetWindowPlacement(w, &wp);
        PrepareMinimized(w, to);
        GetWindowRect(w, &wr);
        if (CaptureWindow(w, wr)) {
            g_preDib = g_warpDib; g_preBmp = g_warp; g_warpDib = nullptr; g_warp = nullptr; g_warpWin = nullptr;
            g_preWin = w; g_preWr = wr; g_preTo = to; g_preMin = true; g_preTime = GetTickCount64();
        }
        BOOL off = TRUE;
        DwmSetWindowAttribute(w, 3, &off, sizeof(off));
        ShowWindow(w, SW_SHOWMINNOACTIVE);
        off = FALSE;
        DwmSetWindowAttribute(w, 3, &off, sizeof(off));
        UnhideTarget();
        return;
    }
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &to, sizeof(to)))) GetWindowRect(w, &to);
    GetWindowRect(w, &wr);
    if (CaptureWindow(w, wr)) {
        g_preDib = g_warpDib; g_preBmp = g_warp; g_warpDib = nullptr; g_warp = nullptr; g_warpWin = nullptr;
        g_preWin = w; g_preWr = wr; g_preTo = to; g_preMin = false; g_preTime = GetTickCount64();
    }
}

static void StopAnim() {
    if (g_th) { DwmUnregisterThumbnail(g_th); g_th = nullptr; }
    if (g_ov) ShowWindow(g_ov, SW_HIDE); if (g_ov2) ShowWindow(g_ov2, SW_HIDE); if (g_aphase) FreeWarp(); UnhideTarget();
    FreeCanvas();
    g_aphase = 0;
}

static void StartOpen(HWND w, int idx) {
    StopAnim();
    RECT to = {};
    if (IsIconic(w)) {
        WINDOWPLACEMENT wp = { sizeof(wp) };
        GetWindowPlacement(w, &wp);
        to = wp.rcNormalPosition;
        if (wp.flags & WPF_RESTORETOMAXIMIZED) {
            MONITORINFO mi = { sizeof(mi) };
            GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
            to = mi.rcWork;
        }
    } else if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &to, sizeof(to)))) {
        GetWindowRect(w, &to);
    }
    HTHUMBNAIL th = nullptr; bool warped = false;
    bool wasMin = IsIconic(w) != FALSE;
    // use the early photo if we have one for this window
    if (cfg.openAnim && cfg.openStyle == 0 && g_ov2 && g_preBmp && g_preWin == w) {
        FreeWarp();
        g_warp = g_preBmp; g_warpDib = g_preDib; g_warpWin = w;
        g_preBmp = nullptr; g_preDib = nullptr; g_preWin = nullptr;
        RECT wr = g_preWr; to = g_preTo;
        g_sx = to.left - wr.left; g_sy = to.top - wr.top; g_sw = to.right - to.left; g_sh = to.bottom - to.top;
        if (g_sx < 0 || g_sy < 0 || g_sw < 2 || g_sh < 2 || g_sx + g_sw > (int)g_warp->GetWidth() || g_sy + g_sh > (int)g_warp->GetHeight()) { g_sx = 0; g_sy = 0; g_sw = g_warp->GetWidth(); g_sh = g_warp->GetHeight(); to = wr; }
        warped = true;
    }
    // no early photo: take it now (a minimized window is restored fully invisible first)
    if (!warped && cfg.openAnim && cfg.openStyle == 0 && wasMin && g_ov2) PrepareMinimized(w, to);
    if (!warped && cfg.openAnim && cfg.openStyle == 0 && g_ov2 && (!wasMin || g_hidWin)) { RECT wr; GetWindowRect(w, &wr); if (CaptureWindow(w, wr)) { g_sx = to.left - wr.left; g_sy = to.top - wr.top; g_sw = to.right - to.left; g_sh = to.bottom - to.top; if (g_sx < 0 || g_sy < 0 || g_sw < 2 || g_sh < 2 || g_sx + g_sw > (int)g_warp->GetWidth() || g_sy + g_sh > (int)g_warp->GetHeight()) { g_sx = 0; g_sy = 0; g_sw = g_warp->GetWidth(); g_sh = g_warp->GetHeight(); to = wr; } warped = true; } }
    if (!warped && g_hidWin) { UnhideTarget(); wasMin = true; }
    if (!warped && (!cfg.openAnim || !g_ov || wasMin || FAILED(DwmRegisterThumbnail(g_ov, w, &th)))) {
        if (wasMin && cfg.openAnim && g_ov) {
            // flat grow for a minimized window: no photo, so grow a plain thumbnail from the restored size
        }
        Activate(w);
        return;
    }
    g_th = th;
    double S = g_scale;
    int ix = g_x + (int)((cfg.pad + idx * (cfg.icon + cfg.pad)) * S);
    int iy = g_y + (int)((g_h - cfg.icon * S) / 2);
    g_from = { ix, iy, ix + (int)(cfg.icon * S), iy + (int)(cfg.icon * S) };
    g_to = to;
    g_target = w;
    g_at0 = GetTickCount64();
    g_aphase = 1; if (warped) SetWindowPos(g_ov2, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void StepAnim() {
    double dur = cfg.openDur;
    double t = (double)(GetTickCount64() - g_at0);
    if (g_aphase == 2) {
        if (t > 90) StopAnim();
        return;
    }
    double p = Clamp01(t / dur); if (g_warp) { RenderWarp(p); if (p >= 1) { Activate(g_target); g_aphase = 2; g_at0 = GetTickCount64(); } return; }
    double u = 1 - p;
    double e = 1 - u * u * u;
    int l = g_from.left + (int)((g_to.left - g_from.left) * e);
    int tp = g_from.top + (int)((g_to.top - g_from.top) * e);
    int r = g_from.right + (int)((g_to.right - g_from.right) * e);
    int b = g_from.bottom + (int)((g_to.bottom - g_from.bottom) * e);
    int w = max(1, r - l), h = max(1, b - tp);
    SetWindowPos(g_ov, HWND_TOPMOST, l, tp, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    DWM_THUMBNAIL_PROPERTIES props = {};
    props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
    props.rcDestination = { 0, 0, w, h };
    props.opacity = (BYTE)(255 * Clamp01(0.3 + p * 3));
    props.fVisible = TRUE;
    props.fSourceClientAreaOnly = FALSE;
    DwmUpdateThumbnailProperties(g_th, &props);
    if (p >= 1) {
        Activate(g_target);
        g_aphase = 2;
        g_at0 = GetTickCount64();
    }
}
// ---------- click ----------
static void OnClick() {
    POINT pt;
    GetCursorPos(&pt);
    int i = HitIndex(pt);
    if (i < 0 || i >= (int)g_wins.size()) return;
    g_suppress = true;
    double k = cfg.anim ? cfg.speed / 100.0 : 1000.0;
    g_t0 = GetTickCount64() - (ULONGLONG)(480 / k + cfg.stay);
    StartOpen(g_wins[i], i);
}
// ---------- drawing ----------
static void Render() {
    double k = cfg.anim ? cfg.speed / 100.0 : 1000.0;
    double tIn = 480 / k, tStay = cfg.stay, tOut = 320 / k;
    double e = (double)(GetTickCount64() - g_t0);
    { POINT cp; GetCursorPos(&cp); RECT dr = { g_x, g_y, g_x + g_w, g_y + g_h }; g_inside = !g_suppress && PtInRect(&dr, cp); g_hi = g_suppress ? -1 : HitIndex(cp); if (g_hi >= 0 && g_hi < (int)g_wins.size() && !g_aphase) PreCapture(g_wins[g_hi]); if (g_inside && e > tIn + tStay) { e = tIn + tStay; g_t0 = GetTickCount64() - (ULONGLONG)e; } } if (e > tIn + tStay + tOut) { HideAll(); return; }

    double inP = Clamp01(e / tIn);
    double inE = Ease(inP);
    double outP = e > tIn + tStay ? Clamp01((e - tIn - tStay) / tOut) : 0;
    double outE = outP * outP;
    double alpha = Clamp01(inP * 3) * (1 - outP) * cfg.opacity / 100.0;

    double S = g_scale;
    int n = (int)g_icons.size();
    double travel = cfg.anim ? cfg.dist * S : 0;
    int off = (int)((1 - inE) * travel + outE * travel);
    int y = g_y + (cfg.top ? -off : off);

    Bitmap canvas(g_w, g_h, PixelFormat32bppPARGB);
    {
        Graphics g(&canvas);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.Clear(Color(0, 0, 0, 0));

        float r = (float)((cfg.glass == 2 ? cfg.radius : 8) * S);
        GraphicsPath path;
        RectF rc(0.5f, 0.5f, (float)g_w - 1.0f, (float)g_h - 1.0f);
        if (r < 1.0f) path.AddRectangle(rc);
        else {
            path.AddArc(rc.X, rc.Y, 2 * r, 2 * r, 180, 90);
            path.AddArc(rc.GetRight() - 2 * r, rc.Y, 2 * r, 2 * r, 270, 90);
            path.AddArc(rc.GetRight() - 2 * r, rc.GetBottom() - 2 * r, 2 * r, 2 * r, 0, 90);
            path.AddArc(rc.X, rc.GetBottom() - 2 * r, 2 * r, 2 * r, 90, 90);
            path.CloseFigure();
        }
        if (true) {
            int a = cfg.glass == 2 ? cfg.tint * 255 / 100 : cfg.tint * 255 / 100 * 6 / 10;
            SolidBrush fill(Color((BYTE)a, cfg.tr, cfg.tg, cfg.tb));
            g.FillPath(&fill, &path);
        }
        if (cfg.border) {
            Pen edge(Color(70, 255, 255, 255), 1.0f);
            g.DrawPath(&edge, &path);
        }

        // icons grow from small to full size inside the dock, one after another
        double startScale = cfg.iconStart / 100.0;
        for (int i = 0; i < n; i++) {
            double p = 1.0, a = 1.0;
            if (cfg.anim) {
                double t = (e - tIn * 0.3 - i * cfg.delay / k) / (360 / k);
                p = Ease(t);
                a = Clamp01(t * 2);
            }
            double hz = 0; if (i < (int)g_hov.size()) { g_hov[i] += (((i == g_hi) ? 1.0 : 0.0) - g_hov[i]) * 0.3; hz = g_hov[i]; } double sz = cfg.icon * S * (startScale + (1 - startScale) * p) * (1 + cfg.hoverZoom / 100.0 * hz);
            if (sz < 1) sz = 1;
            double cx = (cfg.pad + i * (cfg.icon + cfg.pad) + cfg.icon / 2.0) * S;
            double cy = g_h / 2.0;
            ColorMatrix cm = {
                1, 0, 0, 0, 0,
                0, 1, 0, 0, 0,
                0, 0, 1, 0, 0,
                0, 0, 0, (REAL)a, 0,
                0, 0, 0, 0, 1 };
            ImageAttributes ia;
            ia.SetColorMatrix(&cm);
            ia.SetWrapMode(WrapModeTileFlipXY);
            Bitmap* b = g_icons[i];
            RectF dst((REAL)(cx - sz / 2), (REAL)(cy - sz / 2), (REAL)sz, (REAL)sz);
            g.DrawImage(b, dst, 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
        }
    }

    HBITMAP hb = nullptr;
    canvas.GetHBITMAP(Color(0, 0, 0, 0), &hb);
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, hb);
    POINT pos = { g_x, y };
    SIZE size = { g_w, g_h };
    POINT src = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)(alpha * 255), AC_SRC_ALPHA };
    UpdateLayeredWindow(g_bar, screen, &pos, &size, mem, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteObject(hb);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);

    // the glass window is a normal window, so its rounded shape stays clean
    if (cfg.glass != 2)
        SetWindowPos(g_back, nullptr, g_x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void ShowBar(HMONITOR mon) {
    g_mon = mon;
    FreePre();
    ClearIcons();
    EnumWindows(EnumProc, 0);
    if (g_icons.empty()) { HideAll(); return; }

    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    g_mrc = mi.rcMonitor;
    UINT dx = 96, dy = 96;
    g_scale = SUCCEEDED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy)) ? dx / 96.0 : 1.0;

    double S = g_scale;
    int n = (int)g_icons.size();
    g_w = (int)((n * (cfg.icon + cfg.pad) + cfg.pad) * S);
    g_h = (int)((cfg.icon + 20) * S);
    g_x = (g_mrc.left + g_mrc.right - g_w) / 2;
    g_y = cfg.top ? g_mrc.top + (int)(10 * S) : g_mrc.bottom - g_h - (int)(10 * S);

    if (cfg.glass != 2) {
        ApplyGlass(g_back);
        SetWindowPos(g_back, HWND_TOPMOST, g_x, g_y, g_w, g_h, SWP_NOACTIVATE);
        int ins = (int)(1.5 * S);
        int rr = max(0, (int)(cfg.radius * S) - ins);
        SetWindowRgn(g_back, nullptr, TRUE); (void)ins; (void)rr;
        ShowWindow(g_back, SW_SHOWNOACTIVATE);
    } else {
        ShowWindow(g_back, SW_HIDE);
    }
    ShowWindow(g_bar, SW_SHOWNOACTIVATE);
    SetWindowPos(g_bar, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    g_t0 = GetTickCount64();
    g_active = true; g_suppress = false; g_hov.assign(g_icons.size(), 0.0);
    Render();
}

static LRESULT CALLBACK BarProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_NCHITTEST && h != g_bar) return HTTRANSPARENT; if (m == WM_LBUTTONUP && h == g_bar) { OnClick(); return 0; }
    return DefWindowProcW(h, m, wp, lp);
}

// NEW: Tick now respects the trigger zone
static void Tick() {
    POINT pt; GetCursorPos(&pt);
    HMONITOR m = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (cfg.zone == 0) {
        // old behaviour: the dock shows as soon as the mouse enters another monitor
        if (m != g_mon) ShowBar(m);
        else if (g_active) Render();
    } else {
        // zone behaviour: the dock shows when the mouse enters the top (or bottom) part of a monitor
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(m, &mi);
        int height = mi.rcMonitor.bottom - mi.rcMonitor.top;
        int parts = cfg.zone == 1 ? 2 : (cfg.zone == 2 ? 3 : (cfg.zone == 3 ? 4 : 20));
        int zoneH = std::max(4, height / parts);
        bool inZone = cfg.top ? (pt.y < mi.rcMonitor.top + zoneH) : (pt.y >= mi.rcMonitor.bottom - zoneH);
        if (m != g_lastMonSeen || (GetSystemMetrics(SM_CMONITORS) == 1 && !inZone)) { g_lastMonSeen = m; g_zoneArmed = true; }
        if (inZone && g_zoneArmed) { g_zoneArmed = false; ShowBar(m); }
        else if (g_active) Render();
        g_wasInZone = inZone;
    }
    if (g_aphase) StepAnim();
}

static DWORD WINAPI Worker(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput gsi;
    ULONG_PTR token;
    GdiplusStartup(&token, &gsi, nullptr);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = BarProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"MWIBar";
    RegisterClassW(&wc);

    // glass window: not layered, so the region cuts its corners cleanly
    g_back = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"MWIBar", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    int pref = 2; // let Windows round the glass corners
    DwmSetWindowAttribute(g_back, 33, &pref, sizeof(pref));

    // icon window: per pixel alpha
    g_bar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
        L"MWIBar", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    SetTimer(g_bar, 1, 16, nullptr); g_ov = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MWIBar", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr); int rp = 2; DwmSetWindowAttribute(g_ov, 33, &rp, sizeof(rp)); g_ov2 = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, L"MWIBar", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);

    MSG msg;
    while (!g_quit && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_TIMER && msg.hwnd == g_bar) Tick();
        else { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    DestroyWindow(g_bar);
    StopAnim(); FreePre(); DestroyWindow(g_ov2); DestroyWindow(g_ov); DestroyWindow(g_back);
    UnregisterClassW(L"MWIBar", wc.hInstance);
    ClearIcons();
    GdiplusShutdown(token);
    return 0;
}

void Wh_ModSettingsChanged() {
    LoadSettings();
}

BOOL Wh_ModInit() {
    LoadSettings();
    g_thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    return TRUE;
}

void Wh_ModUninit() {
    g_quit = true;
    if (g_bar) PostMessageW(g_bar, WM_NULL, 0, 0);
    if (g_thread) { WaitForSingleObject(g_thread, 3000); CloseHandle(g_thread); }
}
