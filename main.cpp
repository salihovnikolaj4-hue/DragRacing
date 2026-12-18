#include "Common.h"
#include "Clicker.h"
#include "WarmUp.h"
#include "Gear.h"

static int g_moduleHeights[3] = { HOST_WARM_H, HOST_GEAR_H, HOST_CLICK_H };
static constexpr int HOST_ID_WARM = 9001, HOST_ID_GEAR = 9002, HOST_ID_CLICK = 9003;
static constexpr int HOST_ID_MIN = 9004, HOST_ID_CLOSE = 9005, HOST_ID_SETTINGS = 9006;
static bool g_hostClosing = false;
// The host remains hidden until all three child pages have finished building.
static unsigned g_readyModulesMask = 0;
static bool g_hostShownOnce = false;
static bool g_hostSettingsOpen = false;
static int g_hostSettingsReturnModule = 0;
static HWND g_hostHoveredButton = nullptr;
// Sliding active segment for the three top-level module tabs.
static constexpr UINT HOST_TIMER_TAB_ANIM = 9010;
static constexpr ULONGLONG HOST_TAB_ANIM_MS = 400;
static int g_hostTabAnimFrom = 0;
static ULONGLONG g_hostTabAnimStart = 0;
// Smooth liquid height animation for host window resizing
static constexpr UINT HOST_TIMER_HEIGHT_ANIM = 9011;
static constexpr ULONGLONG HOST_HEIGHT_ANIM_MS = 240;
static int g_hostHeightFrom = 0;
static int g_hostHeightTarget = 0;
static ULONGLONG g_hostHeightAnimStart = 0;
static void HostAnimateToHeight(HWND hwnd, int targetH) {
    if (!hwnd || !IsWindow(hwnd)) return;
    RECT hostRc{};
    GetClientRect(hwnd, &hostRc);
    if (hostRc.bottom == targetH && hostRc.right == HOST_W) return;
    if (!g_hostShownOnce || !IsWindowVisible(hwnd)) {
        g_hostHeightAnimStart = 0;
        g_hostHeightTarget = targetH;
        KillTimer(hwnd, HOST_TIMER_HEIGHT_ANIM);
        SetWindowPos(hwnd, nullptr, 0, 0, HOST_W, targetH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    g_hostHeightFrom = hostRc.bottom;
    g_hostHeightTarget = targetH;
    g_hostHeightAnimStart = GetTickCount64();
    SetTimer(hwnd, HOST_TIMER_HEIGHT_ANIM, 8, nullptr);
}
// Tab geometry: 3 module tabs + 1 compact settings tab inside the 16..228 segmented container.
// Touching cells allow seamless sliding highlight across all 4 items.
static constexpr float HOST_TAB_CELL_X[4]  = { 20.0f, 75.0f, 131.0f, 188.0f };
static constexpr float HOST_TAB_SHAPE_X[4] = { 21.0f, 77.0f, 133.0f, 189.0f };
static constexpr float HOST_TAB_SHAPE_W[4] = { 52.0f, 52.0f, 53.0f, 34.0f };
static float HostTabAnimRaw() {
    if (!g_hostTabAnimStart) return 1.0f;
    return std::clamp(static_cast<float>(GetTickCount64() - g_hostTabAnimStart) / static_cast<float>(HOST_TAB_ANIM_MS), 0.0f, 1.0f);
}
static float HostTabAnimProgress() {
    return UgLiquidEase(HostTabAnimRaw());
}
static int HostCurrentTabIndex() {
    return g_hostSettingsOpen ? 3 : std::clamp(g_activeModule.load(), 0, 2);
}
static WNDPROC g_hostButtonOldProc = nullptr;
static LRESULT CALLBACK HostButtonProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    // Owner-drawn host toolbar buttons render from a completed memory bitmap.
    // Prevent the native BUTTON erase from flashing before WM_DRAWITEM.
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_MOUSEMOVE) {
        if (g_hostHoveredButton != h) {
            HWND old = g_hostHoveredButton;
            g_hostHoveredButton = h;
            if (old && IsWindow(old)) InvalidateRect(old, nullptr, FALSE);
            InvalidateRect(h, nullptr, FALSE);
        }
        TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
    } else if (m == WM_MOUSELEAVE) {
        if (g_hostHoveredButton == h) g_hostHoveredButton = nullptr;
        InvalidateRect(h, nullptr, FALSE);
    }
    return CallWindowProcW(g_hostButtonOldProc, h, m, w, l);
}

static void HostInvalidateTabs() {
    if (!g_hostWindow) return;
    for (int id : { HOST_ID_WARM, HOST_ID_GEAR, HOST_ID_CLICK, HOST_ID_SETTINGS }) {
        HWND b = GetDlgItem(g_hostWindow, id);
        if (b) InvalidateRect(b, nullptr, FALSE);
    }
}

static HBRUSH g_hostBtnBrush = nullptr;
void HostSelectModule(int index) {
    if (index < 0 || index > 2 || g_hostClosing) return;
    HWND activePage = g_moduleWindows[index];
    const int oldTab = HostCurrentTabIndex();
    const bool wasSettings = g_hostSettingsOpen;
    if (!wasSettings && oldTab == index && activePage &&
        (GetWindowLongPtrW(activePage, GWL_STYLE) & WS_VISIBLE)) {
        return;
    }
    if (wasSettings) {
        HWND gearPage = g_moduleWindows[1];
        if (gearPage && IsWindow(gearPage)) SendMessageW(gearPage, WM_COMMAND, MAKEWPARAM(113, BN_CLICKED), 0);
        g_hostSettingsOpen = false;
    }
    g_activeModule.store(index);
    // Show and bring the new page to the top BEFORE hiding the old page so the host never exposes an empty frame.
    if (activePage && IsWindow(activePage)) {
        SetWindowPos(activePage, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (index == 1 && !g_hostSettingsOpen) PostMessageW(activePage, HOST_WM_REFRESH_SETTINGS, 0, 0);
        RedrawWindow(activePage, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
    for (int i = 0; i < 3; ++i) {
        if (i == index) continue;
        HWND page = g_moduleWindows[i];
        if (page && IsWindow(page) && (GetWindowLongPtrW(page, GWL_STYLE) & WS_VISIBLE))
            ShowWindow(page, SW_HIDE);
    }
    HostAnimateToHeight(g_hostWindow, HOST_BAR_H + g_moduleHeights[index]);
    // Keep initial hidden-page warm-up instantaneous; animate real user switches from frame 0.
    if (g_hostShownOnce && IsWindowVisible(g_hostWindow) && oldTab >= 0 && oldTab < 4 && oldTab != index) {
        g_hostTabAnimFrom = oldTab;
        g_hostTabAnimStart = GetTickCount64();
        SetTimer(g_hostWindow, HOST_TIMER_TAB_ANIM, 8, nullptr);
        HostInvalidateTabs();
    } else {
        g_hostTabAnimStart = 0;
        HostInvalidateTabs();
    }
}
void HostCloseSettings() {
    if (!g_hostSettingsOpen) return;
    HostSelectModule(g_hostSettingsReturnModule);
}
static int g_hostSettingsHeight = 0;
static void HostOpenSettings() {
    if (g_hostSettingsOpen) return;
    const int oldTab = HostCurrentTabIndex();
    g_hostSettingsReturnModule = g_activeModule.load();
    g_hostSettingsOpen = true;
    g_activeModule.store(1);
    HWND gearPage = g_moduleWindows[1];
    int contentH = g_hostSettingsHeight > 80 ? g_hostSettingsHeight : g_moduleHeights[1];
    if (gearPage && IsWindow(gearPage)) {
        SendMessageW(gearPage, WM_COMMAND, MAKEWPARAM(112, BN_CLICKED), 0);
        RECT pageRc{};
        GetClientRect(gearPage, &pageRc);
        if (pageRc.bottom > 80 && pageRc.bottom < 1200) {
            contentH = pageRc.bottom;
            g_hostSettingsHeight = contentH;
        }
        SetWindowPos(gearPage, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        RedrawWindow(gearPage, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
    for (int i = 0; i < 3; ++i) {
        if (i == 1) continue;
        HWND page = g_moduleWindows[i];
        if (page && IsWindow(page) && (GetWindowLongPtrW(page, GWL_STYLE) & WS_VISIBLE))
            ShowWindow(page, SW_HIDE);
    }
    HostAnimateToHeight(g_hostWindow, HOST_BAR_H + contentH);
    if (g_hostShownOnce && IsWindowVisible(g_hostWindow) && oldTab != 3) {
        g_hostTabAnimFrom = oldTab;
        g_hostTabAnimStart = GetTickCount64();
        SetTimer(g_hostWindow, HOST_TIMER_TAB_ANIM, 8, nullptr);
    } else {
        g_hostTabAnimStart = 0;
    }
    HostInvalidateTabs();
}
static bool g_hostDragging = false;
static POINT g_hostDragStartCursor{};
static POINT g_hostDragStartWindow{};
static LRESULT CALLBACK UnifiedHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case HOST_WM_BEGIN_DRAG: {
        RECT wr{};
        if (GetWindowRect(hwnd, &wr) && GetCursorPos(&g_hostDragStartCursor)) {
            g_hostDragStartWindow.x = wr.left;
            g_hostDragStartWindow.y = wr.top;
            g_hostDragging = true;
            SetCapture(hwnd);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_hostDragging && GetCapture() == hwnd) {
            POINT cursor{};
            if (GetCursorPos(&cursor)) {
                const int x = g_hostDragStartWindow.x + cursor.x - g_hostDragStartCursor.x;
                const int y = g_hostDragStartWindow.y + cursor.y - g_hostDragStartCursor.y;
                SetWindowPos(hwnd, nullptr, x, y, 0, 0,
                    SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (g_hostDragging && GetCapture() == hwnd) {
            g_hostDragging = false;
            ReleaseCapture();
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        g_hostDragging = false;
        break;
    case WM_CREATE: {
        const int ids[6]={HOST_ID_WARM,HOST_ID_GEAR,HOST_ID_CLICK,HOST_ID_SETTINGS,HOST_ID_MIN,HOST_ID_CLOSE};
        const wchar_t* labels[6]={L"WARM",L"GEAR",L"CLICK",L"",L"\u2014",L"\u2715"};
        const int xs[6]={20,75,131,188,240,276};   // first 4 are contiguous inside the 16..228 segmented container
        const int ws[6]={55,56,57,36,28,28};
        const int ys[6]={14,14,14,14,14,14};
        const int hs[6]={28,28,28,28,28,28};
        for(int i=0;i<6;++i) {
            HWND b=CreateWindowW(L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|BS_OWNERDRAW|BS_NOTIFY|WS_CLIPSIBLINGS,
                xs[i],ys[i],ws[i],hs[i],hwnd,(HMENU)(INT_PTR)ids[i],GetModuleHandleW(nullptr),nullptr);
            if (b) SetWindowTheme(b, L"", L"");
            if (b && !g_hostButtonOldProc)
                g_hostButtonOldProc=(WNDPROC)SetWindowLongPtrW(b,GWLP_WNDPROC,(LONG_PTR)HostButtonProc);
            else if (b) SetWindowLongPtrW(b,GWLP_WNDPROC,(LONG_PTR)HostButtonProc);
        }
        return 0;
    }
    case WM_CTLCOLORBTN: {
        if (!g_hostBtnBrush) g_hostBtnBrush = CreateSolidBrush(CLR_BG);
        return reinterpret_cast<LRESULT>(g_hostBtnBrush);
    }
    case WM_DRAWITEM: {
        auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(!d || d->CtlType!=ODT_BUTTON) break;
        int id=(int)d->CtlID;
        bool isTab=(id==HOST_ID_WARM||id==HOST_ID_GEAR||id==HOST_ID_CLICK||id==HOST_ID_SETTINGS);
        bool selected=(id==HOST_ID_SETTINGS && g_hostSettingsOpen) ||
                      (!g_hostSettingsOpen && ((id==HOST_ID_WARM&&g_activeModule.load()==0)||(id==HOST_ID_GEAR&&g_activeModule.load()==1)||(id==HOST_ID_CLICK&&g_activeModule.load()==2)));
        bool hot=(g_hostHoveredButton==d->hwndItem)||(d->itemState&ODS_HOTLIGHT)!=0;
        bool down=(d->itemState&ODS_SELECTED)!=0;
        RECT r=d->rcItem; const int bw=r.right-r.left, bh=r.bottom-r.top;
        if (bw <= 0 || bh <= 0) return TRUE;
        HDC memDC = CreateCompatibleDC(d->hDC);
        HBITMAP memBmp = CreateCompatibleBitmap(d->hDC, bw, bh);
        HGDIOBJ oldBmp = SelectObject(memDC, memBmp);
        {
            Gdiplus::Graphics g(memDC); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::SolidBrush base(isTab ? g_ugTheme.fieldC : g_ugTheme.bgC); g.FillRectangle(&base,0.0f,0.0f,(Gdiplus::REAL)bw,(Gdiplus::REAL)bh);
            Gdiplus::RectF rf(1.0f,1.0f,(float)bw-2.0f,(float)bh-2.0f);
            Gdiplus::Color top,bot,border;
            if (selected) { top=g_ugTheme.btnTop[1]; bot=g_ugTheme.btnBot[1]; border=g_ugTheme.btnBorder[1]; }
            else if (down) { top=g_ugTheme.btnTop[2]; bot=g_ugTheme.btnBot[2]; border=g_ugTheme.btnBorder[2]; }
            else if (hot) { top=g_ugTheme.btnTop[1]; bot=g_ugTheme.btnBot[1]; border=g_ugTheme.btnBorder[1]; }
            else { top=g_ugTheme.btnTop[0]; bot=g_ugTheme.btnBot[0]; border=g_ugTheme.btnBorder[0]; }
            Gdiplus::LinearGradientBrush br(rf,top,bot,Gdiplus::LinearGradientModeVertical);
            float tabOwnX = 0.0f, tabOwnW = (float)bw;   // visible shape of a tab, centres its caption
            Gdiplus::GraphicsPath path; float rad=isTab?7.0f:6.0f; float dia=rad*2;
            path.AddArc(rf.X,rf.Y,dia,dia,180,90); path.AddArc(rf.GetRight()-dia,rf.Y,dia,dia,270,90);
            path.AddArc(rf.GetRight()-dia,rf.GetBottom()-dia,dia,dia,0,90); path.AddArc(rf.X,rf.GetBottom()-dia,dia,dia,90,90); path.CloseFigure();
            float tabCover = selected ? 1.0f : 0.0f;
            if (isTab) {
                // Every tab window draws its own slice of one shared liquid highlight.
                const int idx = id == HOST_ID_WARM ? 0 : (id == HOST_ID_GEAR ? 1 : (id == HOST_ID_CLICK ? 2 : 3));
                const int to = HostCurrentTabIndex();
                float pillX = HOST_TAB_SHAPE_X[to], pillW = HOST_TAB_SHAPE_W[to];
                float squashY = 0.0f;
                if (g_hostTabAnimStart) {
                    const int from = std::clamp(g_hostTabAnimFrom, 0, 3);
                    const float rawT = HostTabAnimRaw();
                    const float t = UgLiquidEase(rawT);
                    const float distScale = std::min(1.5f, 0.85f + 0.32f * std::abs(to - from));
                    const float stretch = UgLiquidStretch(rawT, 15.0f * distScale);
                    squashY = UgLiquidStretch(rawT, 2.6f);
                    pillX = HOST_TAB_SHAPE_X[from] + (HOST_TAB_SHAPE_X[to] - HOST_TAB_SHAPE_X[from]) * t - stretch * 0.5f;
                    pillW = HOST_TAB_SHAPE_W[from] + (HOST_TAB_SHAPE_W[to] - HOST_TAB_SHAPE_W[from]) * t + stretch;
                }
                // Clamp pill against outer track walls so spring overshoot squishes smoothly instead of clipping corners
                const float minWallX = HOST_TAB_SHAPE_X[0];
                const float maxWallX = HOST_TAB_SHAPE_X[3] + HOST_TAB_SHAPE_W[3];
                const float clampedL = std::max(minWallX, pillX);
                const float clampedR = std::min(maxWallX, pillX + pillW);
                const float drawW = std::max(16.0f, clampedR - clampedL);

                tabOwnX = HOST_TAB_SHAPE_X[idx] - HOST_TAB_CELL_X[idx];
                tabOwnW = HOST_TAB_SHAPE_W[idx];
                const float pillLocalX = clampedL - HOST_TAB_CELL_X[idx];
                const float pillH = std::max(14.0f, 26.0f - squashY * 2.0f);
                const float pillY = 1.0f + squashY;
                std::unique_ptr<Gdiplus::GraphicsPath> pill(UgRoundPath(pillLocalX, pillY, drawW, pillH, 7.5f));
                UgFillSoft(g, pill.get());
                if ((hot || down) && !selected) {
                    std::unique_ptr<Gdiplus::GraphicsPath> own(UgRoundPath(tabOwnX, 1.0f, tabOwnW, 26.0f, 7.5f));
                    Gdiplus::SolidBrush hov(g_ugTheme.hoverTint);
                    g.FillPath(&hov, own.get());
                }
                const float ovL = std::max(pillLocalX, tabOwnX);
                const float ovR = std::min(pillLocalX + drawW, tabOwnX + tabOwnW);
                tabCover = std::clamp(std::max(0.0f, ovR - ovL) / std::max(1.0f, tabOwnW), 0.0f, 1.0f);
            } else {
                UgDrawMatteButton(g, 0.0f, 0.0f, (float)bw, (float)bh, 7.0f, hot, down, false, true);
            }
            wchar_t t[32]{}; GetWindowTextW(d->hwndItem,t,32);
            if (id == HOST_ID_SETTINGS || id == HOST_ID_MIN || id == HOST_ID_CLOSE) {
                Gdiplus::Color icCol = (id == HOST_ID_SETTINGS)
                    ? UgLerpColor(hot ? g_ugTheme.textStrongC : g_ugTheme.mutedC, g_ugTheme.textStrongC, tabCover)
                    : ((id == HOST_ID_CLOSE && hot) ? UgColor(g_ugTheme.danger) : (hot ? g_ugTheme.textStrongC : g_ugTheme.mutedC));
                Gdiplus::Pen iconPen(icCol, 1.8f);
                iconPen.SetLineCap(
                    Gdiplus::LineCapRound,
                    Gdiplus::LineCapRound,
                    Gdiplus::DashCapRound);
                iconPen.SetLineJoin(Gdiplus::LineJoinRound);
                const float cx = (id == HOST_ID_SETTINGS) ? (tabOwnX + tabOwnW * 0.5f) : (bw / 2.0f);
                const float cy = bh / 2.0f;

                if (id == HOST_ID_SETTINGS) {
                    // Custom outlined gear, always shown as the 4th segment icon.
                    Gdiplus::PointF gearPoints[32];
                    const float gearRadii[4] = {
                        5.0f, 5.0f, 6.6f, 6.6f
                    };
                    for (int i = 0; i < 32; ++i) {
                        const float angle =
                            -1.57079632679f +
                            static_cast<float>(i) * 0.19634954085f;
                        const float radius = gearRadii[i % 4];
                        gearPoints[i] = Gdiplus::PointF(
                            cx + radius * std::cos(angle),
                            cy + radius * std::sin(angle));
                    }
                    Gdiplus::GraphicsPath gearPath;
                    gearPath.AddPolygon(gearPoints, 32);
                    Gdiplus::Pen gearPen(icCol, 1.15f);
                    gearPen.SetLineJoin(Gdiplus::LineJoinRound);
                    g.DrawPath(&gearPen, &gearPath);
                    g.DrawEllipse(&gearPen,
                        cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
                } else if (id == HOST_ID_MIN) {
                    // Minimize symbol: bright white and perfectly centered.
                    Gdiplus::Pen minPen(
                        hot ? g_ugTheme.textStrongC : g_ugTheme.mutedC, 1.85f);
                    minPen.SetLineCap(
                        Gdiplus::LineCapRound,
                        Gdiplus::LineCapRound,
                        Gdiplus::DashCapRound);
                    g.DrawLine(&minPen,
                        cx - 4.5f, cy,
                        cx + 4.5f, cy);
                } else if (id == HOST_ID_CLOSE) {
                    // Close symbol.
                    g.DrawLine(&iconPen,
                        cx - 4.0f, cy - 4.0f,
                        cx + 4.0f, cy + 4.0f);
                    g.DrawLine(&iconPen,
                        cx + 4.0f, cy - 4.0f,
                        cx - 4.0f, cy + 4.0f);
                }
            } else {
                // Module tab captions.
                Gdiplus::Font tabFont(
                    L"Segoe UI", 11.0f,
                    Gdiplus::FontStyleBold,
                    Gdiplus::UnitPixel);
                Gdiplus::SolidBrush textBrush(
                    UgLerpColor(hot ? g_ugTheme.textC : g_ugTheme.mutedC, g_ugTheme.textStrongC, tabCover));
                Gdiplus::StringFormat textFormat;
                textFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
                textFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(t, -1, &tabFont,
                    Gdiplus::RectF(tabOwnX, 0.0f,
                        tabOwnW, static_cast<float>(bh)),
                    &textFormat, &textBrush);
            }
        } // End GDI+ drawing scope before copying the completed buffer.
        BitBlt(d->hDC, r.left, r.top, bw, bh, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
        return TRUE;
    }
    case WM_TIMER:
        if (wp == HOST_TIMER_TAB_ANIM) {
            HWND tabs[4] = { GetDlgItem(hwnd, HOST_ID_WARM), GetDlgItem(hwnd, HOST_ID_GEAR), GetDlgItem(hwnd, HOST_ID_CLICK), GetDlgItem(hwnd, HOST_ID_SETTINGS) };
            if (HostTabAnimRaw() >= 1.0f) {
                g_hostTabAnimStart = 0;
                KillTimer(hwnd, HOST_TIMER_TAB_ANIM);
            }
            for (HWND b : tabs) if (b) InvalidateRect(b, nullptr, FALSE);
            for (HWND b : tabs) if (b) UpdateWindow(b);   // all four slices are painted in the same tick
            return 0;
        }
        if (wp == HOST_TIMER_HEIGHT_ANIM) {
            if (!g_hostHeightAnimStart) { KillTimer(hwnd, HOST_TIMER_HEIGHT_ANIM); return 0; }
            const float raw = std::clamp(static_cast<float>(GetTickCount64() - g_hostHeightAnimStart) / static_cast<float>(HOST_HEIGHT_ANIM_MS), 0.0f, 1.0f);
            // Monotonic smooth ease-out for window height so it never overshoots past the child page
            const float inv = 1.0f - raw;
            const float eased = 1.0f - inv * inv * inv;
            RECT prevRc{};
            GetClientRect(hwnd, &prevRc);
            const int curH = static_cast<int>(std::lround(g_hostHeightFrom + (g_hostHeightTarget - g_hostHeightFrom) * eased));
            if (curH != prevRc.bottom) {
                SetWindowPos(hwnd, nullptr, 0, 0, HOST_W, curH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                const int activeIdx = g_hostSettingsOpen ? 1 : std::clamp(g_activeModule.load(), 0, 2);
                HWND page = g_moduleWindows[activeIdx];
                if (page && IsWindow(page) && curH > prevRc.bottom) {
                    RECT strip{ 0, std::max<LONG>(0L, prevRc.bottom - HOST_BAR_H - 16), HOST_W, std::max<LONG>(0L, static_cast<LONG>(curH - HOST_BAR_H + 4)) };
                    RedrawWindow(page, &strip, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
                }
            }
            if (raw >= 1.0f) {
                g_hostHeightAnimStart = 0;
                KillTimer(hwnd, HOST_TIMER_HEIGHT_ANIM);
                const int activeIdx = g_hostSettingsOpen ? 1 : std::clamp(g_activeModule.load(), 0, 2);
                HWND page = g_moduleWindows[activeIdx];
                if (page && IsWindow(page)) {
                    RedrawWindow(page, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
                }
            }
            return 0;
        }
        break;
    case HOST_WM_TOGGLE_VISIBILITY:
        HostToggleVisibility(); return 0;
    case HOST_WM_PAGE_READY:
        if ((int)wp >= 0 && (int)wp < 3) {
            g_readyModulesMask |= (1u << (unsigned)wp);
        }
        if (!g_hostShownOnce && g_readyModulesMask == 0x7u) {
            RECT startRc{};
            GetWindowRect(hwnd, &startRc);
            const int finalX = startRc.left;
            const int finalY = startRc.top;
            SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            // Keep g_hostShownOnce = false during off-screen warm-up so height & tab changes snap
            // instantaneously instead of starting height timers that leave empty space at the bottom.
            for (int i = 2; i >= 0; --i) {
                g_activeModule.store(-1);   // force HostSelectModule to do the full switch
                HostSelectModule(i);
                RedrawWindow(hwnd, nullptr, nullptr,
                    RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
            }
            KillTimer(hwnd, HOST_TIMER_HEIGHT_ANIM);
            KillTimer(hwnd, HOST_TIMER_TAB_ANIM);
            g_hostHeightAnimStart = 0;
            g_hostTabAnimStart = 0;
            const int finalH = HOST_BAR_H + g_moduleHeights[0];
            SetWindowPos(hwnd, nullptr, finalX, finalY, HOST_W, finalH,
                SWP_NOZORDER | SWP_NOACTIVATE);
            HRGN rgn = CreateRoundRectRgn(0, 0, HOST_W + 1, finalH + 1, 24, 24);
            if (rgn && !SetWindowRgn(hwnd, rgn, FALSE)) DeleteObject(rgn);
            g_hostShownOnce = true;
            RedrawWindow(hwnd, nullptr, nullptr,
                RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
        if ((int)wp == 1 && g_hostSettingsOpen && g_moduleWindows[1] && IsWindow(g_moduleWindows[1]))
            SendMessageW(g_moduleWindows[1], WM_COMMAND, MAKEWPARAM(112, BN_CLICKED), 0);
        return 0;
    case HOST_WM_SET_CAPTURE_MODE:
        ApplyCaptureAffinity(hwnd);
        return 0;
    case HOST_WM_CONTENT_HEIGHT: {
        int i=(int)wp, h=(int)lp;
        if(i>=0 && i<3 && h>80 && h<1200) {
            if (i == 1 && g_hostSettingsOpen) {
                g_hostSettingsHeight = h;
            } else {
                g_moduleHeights[i] = h;
            }
            if((g_hostSettingsOpen && i == 1) || (!g_hostSettingsOpen && g_activeModule.load() == i)) {
                HostAnimateToHeight(hwnd, HOST_BAR_H + h);
            }
        }
        return 0;
    }
    case WM_COMMAND:
        if (HIWORD(wp) != BN_CLICKED) break;
        switch(LOWORD(wp)) {
        case HOST_ID_WARM: HostSelectModule(0); return 0;
        case HOST_ID_GEAR: HostSelectModule(1); return 0;
        case HOST_ID_CLICK: HostSelectModule(2); return 0;
        case HOST_ID_SETTINGS: HostOpenSettings(); return 0;
        case HOST_ID_MIN: ShowWindow(hwnd,SW_HIDE); return 0;
        case HOST_ID_CLOSE: {
            SetFocus(hwnd);
            for (int i = 0; i < 3; ++i) {
                if (g_moduleWindows[i] && IsWindow(g_moduleWindows[i])) {
                    SendMessageW(g_moduleWindows[i], WM_COMMAND, MAKEWPARAM(0, EN_KILLFOCUS), 0);
                }
            }
            DestroyWindow(hwnd);
            return 0;
        }
        }
        break;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&p);
        // Keep all interactive host buttons in the client hit-test area so
        // Windows can route mouse input to the child buttons. Only the gaps
        // between them are treated as a caption/drag surface.
        if(p.y>=0 && p.y<HOST_BAR_H &&
           !((p.x>=16&&p.x<228)||
             (p.x>=240&&p.x<268)||(p.x>=276&&p.x<304))) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_SIZE: {
        static int s_lastRgnW = 0, s_lastRgnH = 0;
        const int nw = LOWORD(lp), nh = HIWORD(lp);
        if (nw > 0 && nh > 0 && (nw != s_lastRgnW || nh != s_lastRgnH)) {
            s_lastRgnW = nw; s_lastRgnH = nh;
            HRGN rgn = CreateRoundRectRgn(0, 0, nw + 1, nh + 1, 24, 24);
            // Pass FALSE so DWM updates the rounded clip without forcing a blank erase flicker mid-animation
            if (rgn && !SetWindowRgn(hwnd, rgn, FALSE)) DeleteObject(rgn);
        }
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_ACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        UgPaintBuffered(hwnd, [&](HDC dc) {
            RECT r{};
            GetClientRect(hwnd, &r);
            HBRUSH b = CreateSolidBrush(CLR_BG);
            FillRect(dc, &r, b);
            DeleteObject(b);
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            UgDrawField(g, 16, 10, 212, 36, 10.0f);
        });
        return 0;
    }
    case UG_WM_THEME: {
        UgApplyMatteWindowChrome(hwnd, g_ugTheme.dark);
        HBRUSH oldClassBg = reinterpret_cast<HBRUSH>(SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(CreateSolidBrush(CLR_BG))));
        if (oldClassBg) DeleteObject(oldClassBg);
        if (g_hostBtnBrush) { DeleteObject(g_hostBtnBrush); g_hostBtnBrush = nullptr; }
        for (HWND c = GetWindow(hwnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            DWORD pid = 0;
            if (GetWindowThreadProcessId(c, &pid) == GetCurrentThreadId()) InvalidateRect(c, nullptr, FALSE);   // host buttons only
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        UpdateWindow(hwnd);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, HOST_TIMER_TAB_ANIM);
        g_hostTabAnimStart = 0;
        g_hostClosing=true;
        for (int i = 0; i < 3; ++i) {
            if (g_moduleWindows[i] && IsWindow(g_moduleWindows[i])) {
                SendMessageW(g_moduleWindows[i], WM_COMMAND, MAKEWPARAM(0, EN_KILLFOCUS), 0);
                SendMessageW(g_moduleWindows[i], WM_DESTROY, 0, 0);
            }
            if (g_moduleThreadIds[i]) PostThreadMessageW(g_moduleThreadIds[i], WM_QUIT, 0, 0);
        }
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}


static DWORD WINAPI RunClicker(void*) {
    return (DWORD)ClickerModule::ModuleMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineA(), SW_SHOW);
}
// ---- theme persistence and notification --------------------------------------------------
void UgSetTheme(bool dark) {
    if (g_ugTheme.dark == dark) return;
    UgApplyTheme(dark);
    UgSaveThemeToDisk(dark);
    // Every window rebuilds its brushes and repaints on its own thread.
    if (g_hostWindow && IsWindow(g_hostWindow)) PostMessageW(g_hostWindow, UG_WM_THEME, 0, 0);
    for (int i = 0; i < 3; ++i)
        if (g_moduleWindows[i] && IsWindow(g_moduleWindows[i])) PostMessageW(g_moduleWindows[i], UG_WM_THEME, 0, 0);
}

static DWORD WINAPI RunWarmUp(void*) {
    return (DWORD)WarmUpModule::app::AppMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineW(), SW_SHOW);
}
static DWORD WINAPI RunGear(void*) {
    return (DWORD)GearModule::ModuleMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineA(), SW_SHOW);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    BOOL elevated=FALSE; HANDLE token=nullptr;
    if(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) {
        TOKEN_ELEVATION info{}; DWORD cb=sizeof(info);
        if(GetTokenInformation(token,TokenElevation,&info,sizeof(info),&cb)) elevated=info.TokenIsElevated;
        CloseHandle(token);
    }
    if(!elevated) {
        wchar_t path[MAX_PATH]{}; GetModuleFileNameW(nullptr,path,MAX_PATH);
        SHELLEXECUTEINFOW sei{sizeof(sei)}; sei.lpVerb=L"runas"; sei.lpFile=path; sei.nShow=SW_SHOWNORMAL;
        return ShellExecuteExW(&sei)?0:1;
    }

    SetProcessDPIAware();
    UgApplyTheme(UgLoadThemeFromDisk());   // before any window or brush is created
    ULONG_PTR hostGpToken=0;
    Gdiplus::GdiplusStartupInput gp{};
    Gdiplus::GdiplusStartup(&hostGpToken,&gp,nullptr);

    WNDCLASSW wc{}; wc.lpfnWndProc=UnifiedHostProc; wc.hInstance=hInst;
    wc.hCursor=LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); wc.hbrBackground=CreateSolidBrush(CLR_BG);
    wc.lpszClassName=L"UGUnifiedHostClass"; RegisterClassW(&wc);

    int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
    int x=std::max(10,(sw-HOST_W)/2), y=std::max(10,(sh-(HOST_BAR_H+HOST_WARM_H))/2);
    g_hostWindow=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"",
        WS_POPUP|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,x,y,HOST_W,HOST_BAR_H+HOST_WARM_H,
        nullptr,nullptr,hInst,nullptr);
    if(!g_hostWindow) { Gdiplus::GdiplusShutdown(hostGpToken); return 1; }

    ApplyCaptureAffinity(g_hostWindow);
    UgApplyMatteWindowChrome(g_hostWindow, g_ugTheme.dark);

    // Create the three original module windows as child pages. Each module retains
    // its original UI thread, event loop, controls, settings and execution engine.
    g_moduleThreads[0]=CreateThread(nullptr,0,RunWarmUp,nullptr,0,&g_moduleThreadIds[0]);
    g_moduleThreads[1]=CreateThread(nullptr,0,RunGear,nullptr,0,&g_moduleThreadIds[1]);
    g_moduleThreads[2]=CreateThread(nullptr,0,RunClicker,nullptr,0,&g_moduleThreadIds[2]);

    // Keep the host hidden until all module threads have built and painted
    // their initial pages. HOST_WM_PAGE_READY reveals the complete interface.

    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }

    g_hostClosing=true;
    for(int i=0;i<3;++i) if(g_moduleThreadIds[i]) PostThreadMessageW(g_moduleThreadIds[i],WM_QUIT,0,0);
    for(int i=0;i<3;++i) if(g_moduleThreads[i]) { WaitForSingleObject(g_moduleThreads[i],5000); CloseHandle(g_moduleThreads[i]); }
    if(g_hostWindow && IsWindow(g_hostWindow)) DestroyWindow(g_hostWindow);
    Gdiplus::GdiplusShutdown(hostGpToken);
    return (int)msg.wParam;
}
