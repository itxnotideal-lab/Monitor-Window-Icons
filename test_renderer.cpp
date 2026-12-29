#define NOMINMAX
#include <windows.h>
#include <vector>
#include "renderer.h"
#include "vs.h"
#include "ps.h"
const unsigned int g_vsLen = sizeof(g_vsBytes);
const unsigned int g_psLen = sizeof(g_psBytes);

#pragma comment(lib, "user32.lib")

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    RECT mon = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };

    Renderer r;
    if (!r.Init(inst, mon)) {
        MessageBoxW(nullptr, L"Renderer init failed", L"test", MB_OK);
        return 1;
    }

    // A plain picture: blue gradient, light border, white stripes.
    const int pw = 800, ph = 500;
    std::vector<unsigned int> pix(pw * ph);
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++) {
            unsigned int b = 120 + y * 100 / ph, g = 60 + x * 80 / pw, rr = 40;
            if (x < 6 || y < 6 || x >= pw - 6 || y >= ph - 6) { b = g = rr = 230; }
            else if ((y / 50) % 2 == 0 && y % 50 < 4) { b = g = rr = 255; }
            pix[y * pw + x] = 0xFF000000 | (rr << 16) | (g << 8) | b;
        }
    if (!r.SetPicture(pix.data(), pw, ph, pw * 4)) return 2;

    RECT icon = { mon.right / 2 - 24, 12, mon.right / 2 + 24, 60 };
    RECT win  = { mon.right / 2 - pw / 2, mon.bottom / 2 - ph / 2,
                  mon.right / 2 + pw / 2, mon.bottom / 2 + ph / 2 };

    int round = 0;
    while (!(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
        int style = round % 6;          // 0 to 5, see RendererBuildMesh
        int easing = (round / 6) % 3;   // 0 smooth, 1 springy, 2 liquid
        if (!r.rtv) return 3;
        if (!RendererPlay(r, icon, win, style, easing, 600, true)) return 4;
        Sleep(800);
        if (!RendererPlay(r, icon, win, style, easing, 600, false)) return 4;
        RendererHide(r);
        Sleep(600);
        round++;
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    }
    return 0;
}
