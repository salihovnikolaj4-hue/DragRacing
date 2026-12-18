#include "Common.h"

void ApplyCaptureAffinity(HWND hwnd) {
    if (hwnd && IsWindow(hwnd))
        SetWindowDisplayAffinity(hwnd, g_screenshotMode.load(std::memory_order_relaxed) ? 0 : UG_WDA_EXCLUDEFROMCAPTURE);
}

void HostToggleVisibility() {
    if (!g_hostWindow || !IsWindow(g_hostWindow)) return;
    if (IsIconic(g_hostWindow)) ShowWindow(g_hostWindow, SW_RESTORE);
    else if (IsWindowVisible(g_hostWindow)) ShowWindow(g_hostWindow, SW_HIDE);
    else ShowWindow(g_hostWindow, SW_SHOWNOACTIVATE);
    if (IsWindowVisible(g_hostWindow) && !IsIconic(g_hostWindow)) UpdateWindow(g_hostWindow);
}

void HostBeginDrag() {
    if (!g_hostWindow || !IsWindow(g_hostWindow)) return;
    SendMessageW(g_hostWindow, HOST_WM_BEGIN_DRAG, 0, 0);
}

bool ComboItemsMatch(HWND combo, const std::vector<std::wstring>& items) {
    if (!combo || !IsWindow(combo)) return false;
    const LRESULT count = SendMessageW(combo, CB_GETCOUNT, 0, 0);
    if (count != static_cast<LRESULT>(items.size())) return false;
    for (LRESULT i = 0; i < count; ++i) {
        LRESULT len = SendMessageW(combo, CB_GETLBTEXTLEN, i, 0);
        if (len < 0) return false;
        std::wstring value(static_cast<size_t>(len) + 1, L'\0');
        SendMessageW(combo, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(value.data()));
        value.resize(static_cast<size_t>(len));
        if (value != items[static_cast<size_t>(i)]) return false;
    }
    return true;
}

void SyncComboItems(HWND combo, const std::vector<std::wstring>& items, int selection) {
    if (!combo || !IsWindow(combo)) return;
    if (!ComboItemsMatch(combo, items)) {
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (const auto& item : items)
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    }
    const int count = static_cast<int>(items.size());
    selection = count ? std::clamp(selection, 0, count - 1) : -1;
    if (SendMessageW(combo, CB_GETCURSEL, 0, 0) != selection)
        SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(selection), 0);
}

bool SetTextIfChanged(HWND control, const std::wstring& value) {
    if (!control || !IsWindow(control)) return false;
    int len = GetWindowTextLengthW(control);
    std::wstring current(static_cast<size_t>(len) + 1, L'\0');
    if (len > 0) GetWindowTextW(control, current.data(), len + 1);
    current.resize(static_cast<size_t>(len));
    if (current != value) {
        SetWindowTextW(control, value.c_str());
        return true;
    }
    return false;
}

bool SetTextIfChangedA(HWND control, const std::string& value) {
    if (!control || !IsWindow(control)) return false;
    int len = GetWindowTextLengthA(control);
    std::string current(static_cast<size_t>(len) + 1, '\0');
    if (len > 0) GetWindowTextA(control, current.data(), len + 1);
    current.resize(static_cast<size_t>(len));
    if (current != value) {
        SetWindowTextA(control, value.c_str());
        return true;
    }
    return false;
}

// Dirty-region accumulator used by a page's layout pass. While a page is laying
// out its controls it records only the rectangles that really changed
// (a control shown/hidden or moved/resized) so that afterwards just those areas
// are repainted instead of the entire window. It is thread_local because every
// module runs its own UI thread.
ScopedLayoutPaint::ScopedLayoutPaint(HWND w) : wnd(w), saved(t_layoutDirty) {
    t_layoutDirty.parent = w;
    t_layoutDirty.any = false;
    t_layoutDirty.rc = RECT{ 0, 0, 0, 0 };
}

ScopedLayoutPaint::~ScopedLayoutPaint() {
    const bool any = t_layoutDirty.any;
    RECT dirty = t_layoutDirty.rc;
    t_layoutDirty = saved;
    if (any && wnd && IsWindow(wnd)) {
        RECT client{};
        GetClientRect(wnd, &client);
        if (IntersectRect(&dirty, &dirty, &client))
            RedrawWindow(wnd, &dirty, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
    }
}

void LayoutDirtyUnion(const RECT& r) {
    if (!t_layoutDirty.parent) return;
    if (!t_layoutDirty.any) {
        t_layoutDirty.rc = r;
        t_layoutDirty.any = true;
    } else {
        UnionRect(&t_layoutDirty.rc, &t_layoutDirty.rc, &r);
    }
}

bool SetControlVisible(HWND control, bool visible) {
    if (!control || !IsWindow(control)) return false;
    const bool currentlyVisible = (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != 0;
    if (currentlyVisible != visible) {
        if (t_layoutDirty.parent && GetParent(control) == t_layoutDirty.parent) {
            RECT wr{};
            GetWindowRect(control, &wr);
            MapWindowPoints(HWND_DESKTOP, t_layoutDirty.parent, reinterpret_cast<POINT*>(&wr), 2);
            LayoutDirtyUnion(wr);
        }
        ShowWindow(control, visible ? SW_SHOWNA : SW_HIDE);
        return true;
    }
    return false;
}

bool SetWindowBoundsIfChanged(HWND control, int x, int y, int w, int h) {
    if (!control || !IsWindow(control)) return false;
    RECT wr{};
    GetWindowRect(control, &wr);
    HWND parent = GetParent(control);
    POINT pt{ wr.left, wr.top };
    if (parent) ScreenToClient(parent, &pt);
    const int curW = wr.right - wr.left;
    const int curH = wr.bottom - wr.top;
    if (pt.x == x && pt.y == y && curW == w && curH == h) return false;
    const RECT oldRc{ pt.x, pt.y, pt.x + curW, pt.y + curH };
    SetWindowPos(control, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    if (t_layoutDirty.parent && parent == t_layoutDirty.parent) {
        // The move is done with SWP_NOREDRAW, so both the old and the new
        // position must be repainted. The rectangle is re-read afterwards
        // because some controls (e.g. drop-down combo boxes, whose requested
        // height includes the list) end up with a different size than asked;
        // when nothing actually moved nothing is marked dirty.
        RECT newRc{};
        GetWindowRect(control, &newRc);
        MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<POINT*>(&newRc), 2);
        if (!EqualRect(&oldRc, &newRc)) {
            LayoutDirtyUnion(oldRc);
            LayoutDirtyUnion(newRc);
        }
    }
    return true;
}

void SetFontIfChanged(HWND control, HFONT font) {
    if (!control || !IsWindow(control) || !font) return;
    if (reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0)) != font)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
}

// =============================================================================
// Shared design system: 320 px wide pages, 8 px grid, rounded section cards.
// Every module uses the same geometry so spacing is identical everywhere.
// =============================================================================
// ---------------------------------------------------------------------------
// Theme: one runtime palette used by every module (Dark / Light, Claude style warm greys).
// ---------------------------------------------------------------------------

void UgApplyTheme(bool dark) {
    UgTheme t;
    auto C = [](int r, int g, int b) { return Gdiplus::Color(255, (BYTE)r, (BYTE)g, (BYTE)b); };
    t.dark = dark;
    if (dark) {
        // Borderless Matte Graphite — Dark (clear tonal hierarchy: bg < card < action btn < active pill)
        t.bg = RGB(18, 18, 20); t.card = RGB(26, 26, 29); t.field = RGB(13, 13, 15); t.border = RGB(26, 26, 29);
        t.text = RGB(240, 240, 244); t.textStrong = RGB(255, 255, 255); t.muted = RGB(138, 138, 148); t.dim = RGB(80, 80, 88);
        t.listSel = RGB(40, 40, 46); t.ok = RGB(74, 222, 128); t.warn = RGB(250, 204, 21); t.danger = RGB(248, 113, 113);
        t.btnTop[0] = C(36, 36, 41); t.btnBot[0] = C(36, 36, 41); t.btnBorder[0] = C(36, 36, 41);
        t.btnTop[1] = C(48, 48, 55); t.btnBot[1] = C(48, 48, 55); t.btnBorder[1] = C(48, 48, 55);
        t.btnTop[2] = C(22, 22, 25); t.btnBot[2] = C(22, 22, 25); t.btnBorder[2] = C(22, 22, 25);
        t.btnDisTop = C(24, 24, 27); t.btnDisBot = C(24, 24, 27); t.btnDisBorder = C(24, 24, 27);
        t.icon[0] = C(156, 156, 166); t.icon[1] = C(255, 255, 255); t.icon[2] = C(115, 115, 125);
        t.soft = C(44, 44, 51); t.softBorder = C(44, 44, 51); t.hoverTint = Gdiplus::Color(20, 255, 255, 255);
        t.toggleOnTrack = C(52, 211, 122); t.toggleOffKnob = C(150, 150, 160); t.toggleOnKnob = C(255, 255, 255);
    } else {
        // Borderless Matte Stone — Light
        t.bg = RGB(240, 240, 244); t.card = RGB(255, 255, 255); t.field = RGB(232, 232, 237); t.border = RGB(255, 255, 255);
        t.text = RGB(24, 24, 27); t.textStrong = RGB(9, 9, 11); t.muted = RGB(113, 113, 122); t.dim = RGB(168, 168, 178);
        t.listSel = RGB(224, 224, 232); t.ok = RGB(22, 163, 74); t.warn = RGB(202, 138, 4); t.danger = RGB(220, 38, 38);
        t.btnTop[0] = C(236, 236, 242); t.btnBot[0] = C(236, 236, 242); t.btnBorder[0] = C(236, 236, 242);
        t.btnTop[1] = C(224, 224, 232); t.btnBot[1] = C(224, 224, 232); t.btnBorder[1] = C(224, 224, 232);
        t.btnTop[2] = C(214, 214, 224); t.btnBot[2] = C(214, 214, 224); t.btnBorder[2] = C(214, 214, 224);
        t.btnDisTop = C(244, 244, 248); t.btnDisBot = C(244, 244, 248); t.btnDisBorder = C(244, 244, 248);
        t.icon[0] = C(102, 102, 112); t.icon[1] = C(9, 9, 11); t.icon[2] = C(64, 64, 74);
        t.soft = C(255, 255, 255); t.softBorder = C(255, 255, 255); t.hoverTint = Gdiplus::Color(14, 0, 0, 0);
        t.toggleOnTrack = C(34, 197, 94); t.toggleOffKnob = C(156, 156, 166); t.toggleOnKnob = C(255, 255, 255);
    }
    auto fromRef = [&](COLORREF c) { return C(GetRValue(c), GetGValue(c), GetBValue(c)); };
    t.bgC = fromRef(t.bg); t.cardC = fromRef(t.card); t.fieldC = fromRef(t.field); t.borderC = fromRef(t.border);
    t.textC = fromRef(t.text); t.textStrongC = fromRef(t.textStrong); t.mutedC = fromRef(t.muted); t.dimC = fromRef(t.dim);
    g_ugTheme = t;
}

// Smooth spring-like iOS ease with subtle organic settle
float UgLiquidEase(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    const float raw  = 1.0f - std::exp(-6.2f * t) * std::cos(6.4f * t);
    const float endV = 1.0f - std::exp(-6.2f) * std::cos(6.4f);
    return raw / endV;
}

float UgLiquidStretch(float t, float maxStretch) {
    t = std::clamp(t, 0.0f, 1.0f);
    return std::sin(t * 3.14159265358979323846f) * maxStretch;
}

void UgApplyMatteWindowChrome(HWND hwnd, bool dark) {
    if (!hwnd || !IsWindow(hwnd)) return;
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_LAYERED) {
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
    }

    typedef HRESULT (WINAPI *PFNDWM)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        auto fn = reinterpret_cast<PFNDWM>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
        if (fn) {
            DWORD ncrp = 1; // DWMNCRP_DISABLED — completely removes the Windows 11 DWM drop shadow
            fn(hwnd, 2, &ncrp, sizeof(ncrp));
            DWORD pref = 1; // DWMWCP_DONOTROUND — prevents DWM from re-attaching a shadow
            fn(hwnd, 33, &pref, sizeof(pref));
            DWORD darkVal = dark ? 1 : 0;
            fn(hwnd, 20, &darkVal, sizeof(darkVal)); // DWMWA_USE_IMMERSIVE_DARK_MODE
            COLORREF borderNone = 0xFFFFFFFEu; // DWMWA_COLOR_NONE
            fn(hwnd, 34, &borderNone, sizeof(borderNone));
        }
        FreeLibrary(dwm);
    }
    RECT rc{};
    if (GetClientRect(hwnd, &rc) && rc.right > 0 && rc.bottom > 0) {
        HRGN rgn = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, 24, 24);
        if (rgn && !SetWindowRgn(hwnd, rgn, TRUE)) DeleteObject(rgn);
    }
}

// Active segmented pill — clean flat matte surface, zero border
void UgFillSoft(Gdiplus::Graphics& g, Gdiplus::GraphicsPath* p) {
    if (!p) return;
    Gdiplus::RectF b{};
    p->GetBounds(&b);
    if (b.Width <= 0.5f || b.Height <= 0.5f) return;

    if (!g_ugTheme.dark) {
        Gdiplus::GraphicsState st = g.Save();
        g.TranslateTransform(0.0f, 1.0f);
        Gdiplus::SolidBrush sh(Gdiplus::Color(20, 0, 0, 0));
        g.FillPath(&sh, p);
        g.Restore(st);
    }
    Gdiplus::SolidBrush fill(g_ugTheme.soft);
    g.FillPath(&fill, p);
}

// Borderless matte button with 3 clear hierarchy tiers:
//  - ghost: invisible at rest, unified centered hover pad (28x28 inside 32x32) on hover/press
//  - quiet: low-contrast secondary chip (used for Bind buttons)
//  - normal: primary tonal action button (+ Add gear, - Remove, Edit Steps, Select area)
void UgDrawMatteButton(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, bool hovered, bool pressed, bool disabled, bool ghost, bool quiet) {
    if (w <= 2.0f || h <= 2.0f) return;
    if (ghost && !hovered && !pressed) return;

    float bx = x, by = y, bw = w, bh = h;
    if (ghost && w >= 28.0f && h >= 28.0f && std::abs(w - h) <= 4.0f) {
        // Unified 28x28 optical hover pad for all square icon buttons (+, trash, pencil, dropper, min/close)
        const float pad = pressed ? 2.5f : 2.0f;
        bx = x + pad; by = y + pad;
        bw = std::max(2.0f, w - pad * 2.0f);
        bh = std::max(2.0f, h - pad * 2.0f);
    } else {
        const float inset = pressed ? 1.0f : 0.4f;
        bx = x + inset; by = y + inset;
        bw = std::max(2.0f, w - inset * 2.0f);
        bh = std::max(2.0f, h - inset * 2.0f);
    }
    const float br = std::min(r, std::min(bw, bh) * 0.48f);

    std::unique_ptr<Gdiplus::GraphicsPath> path(UgRoundPath(bx, by, bw, bh, br));

    Gdiplus::Color fillCol;
    if (disabled) {
        fillCol = g_ugTheme.btnDisTop;
    } else if (pressed) {
        fillCol = g_ugTheme.btnTop[2];
    } else if (hovered) {
        fillCol = quiet
            ? (g_ugTheme.dark ? Gdiplus::Color(255, 44, 44, 50) : Gdiplus::Color(255, 228, 228, 236))
            : g_ugTheme.btnTop[1];
    } else if (quiet) {
        // Low-contrast resting surface for secondary utility chips (e.g. Bind)
        fillCol = g_ugTheme.dark
            ? Gdiplus::Color(255, 32, 32, 36)
            : Gdiplus::Color(255, 242, 242, 247);
    } else {
        fillCol = g_ugTheme.btnTop[0];
    }

    Gdiplus::SolidBrush fill(fillCol);
    g.FillPath(&fill, path.get());
}

// Unified 11x11 optical icon set — consistent 1.50px round stroke across all editing/deletion icons
void UgDrawTrashIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;
    Gdiplus::Pen pen(col, 1.50f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);

    // Lid + handle
    g.DrawLine(&pen, cx - 5.0f, cy - 3.3f, cx + 5.0f, cy - 3.3f);
    Gdiplus::GraphicsPath handle;
    handle.AddLine(cx - 2.0f, cy - 3.3f, cx - 1.8f, cy - 5.2f);
    handle.AddLine(cx - 1.8f, cy - 5.2f, cx + 1.8f, cy - 5.2f);
    handle.AddLine(cx + 1.8f, cy - 5.2f, cx + 2.0f, cy - 3.3f);
    g.DrawPath(&pen, &handle);

    // Tapered body
    Gdiplus::GraphicsPath body;
    body.AddLine(cx - 3.8f, cy - 3.1f, cx - 3.1f, cy + 5.0f);
    body.AddLine(cx - 3.1f, cy + 5.0f, cx + 3.1f, cy + 5.0f);
    body.AddLine(cx + 3.1f, cy + 5.0f, cx + 3.8f, cy - 3.1f);
    g.DrawPath(&pen, &body);

    // Subtle inner ribs
    Gdiplus::Pen ribPen(col, 1.30f);
    ribPen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    g.DrawLine(&ribPen, cx - 1.3f, cy - 0.9f, cx - 1.1f, cy + 2.9f);
    g.DrawLine(&ribPen, cx + 1.3f, cy - 0.9f, cx + 1.1f, cy + 2.9f);
}

void UgDrawPlusIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    // Draw as ONE single 12-point cross polygon so strokes never overlap/double-blend at the center
    const float cx = std::floor(w * 0.5f);
    const float cy = std::floor(h * 0.5f);
    const float r = 5.0f;
    const float t = 0.80f;
    Gdiplus::PointF pts[12] = {
        { cx - t, cy - r }, { cx + t, cy - r },
        { cx + t, cy - t }, { cx + r, cy - t },
        { cx + r, cy + t }, { cx + t, cy + t },
        { cx + t, cy + r }, { cx - t, cy + r },
        { cx - t, cy + t }, { cx - r, cy + t },
        { cx - r, cy - t }, { cx - t, cy - t }
    };
    Gdiplus::SolidBrush br(col);
    g.FillPolygon(&br, pts, 12);
}

void UgDrawMinusIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    const float cx = std::floor(w * 0.5f);
    const float cy = std::floor(h * 0.5f);
    const float r = 5.0f;
    const float t = 0.80f;
    Gdiplus::SolidBrush br(col);
    g.FillRectangle(&br, cx - r, cy - t, r * 2.0f, t * 2.0f);
}

void UgDrawPencilIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    const float cx = w * 0.5f, cy = h * 0.5f;
    Gdiplus::Pen pen(col, 1.50f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::PointF pts[5] = {
        { cx - 5.0f, cy + 5.0f },
        { cx - 4.1f, cy + 1.5f },
        { cx + 2.3f, cy - 4.9f },
        { cx + 4.9f, cy - 2.3f },
        { cx - 1.5f, cy + 4.1f }
    };
    g.DrawPolygon(&pen, pts, 5);
    g.DrawLine(&pen, cx + 0.9f, cy - 3.5f, cx + 3.5f, cy - 0.9f);
}

void UgDrawChevronIcon(Gdiplus::Graphics& g, float w, float h, bool up, const Gdiplus::Color& col) {
    const float cx = w * 0.5f;
    const float cy = h * 0.5f + (up ? 0.5f : -0.5f);
    const float ax = 3.8f, ay = 2.0f;
    Gdiplus::Pen pen(col, 1.50f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::GraphicsPath p;
    if (up) {
        p.AddLine(cx - ax, cy + ay, cx, cy - ay);
        p.AddLine(cx, cy - ay, cx + ax, cy + ay);
    } else {
        p.AddLine(cx - ax, cy - ay, cx, cy + ay);
        p.AddLine(cx, cy + ay, cx + ax, cy - ay);
    }
    g.DrawPath(&pen, &p);
}

void UgDrawCopyIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;
    Gdiplus::Pen pen(col, 1.45f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);

    // Front rounded sheet (bottom-right)
    std::unique_ptr<Gdiplus::GraphicsPath> front(UgRoundPath(cx - 2.0f, cy - 2.0f, 7.2f, 7.6f, 1.6f));
    g.DrawPath(&pen, front.get());

    // Back sheet (top-left L-outline so lines don't collide inside front sheet)
    Gdiplus::GraphicsPath back;
    back.AddLine(cx - 2.4f, cy + 2.2f, cx - 3.6f, cy + 2.2f);
    back.AddArc(cx - 5.2f, cy - 0.6f, 3.2f, 2.8f, 90.0f, 90.0f);
    back.AddLine(cx - 5.2f, cy + 0.8f, cx - 5.2f, cy - 3.8f);
    back.AddArc(cx - 5.2f, cy - 5.4f, 3.2f, 3.2f, 180.0f, 90.0f);
    back.AddLine(cx - 3.6f, cy - 5.4f, cx + 0.8f, cy - 5.4f);
    back.AddArc(cx - 0.8f, cy - 5.4f, 3.0f, 3.0f, 270.0f, 90.0f);
    g.DrawPath(&pen, &back);
}

void UgDrawPasteIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col) {
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;
    Gdiplus::Pen pen(col, 1.45f);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);

    // Top clipboard clip
    std::unique_ptr<Gdiplus::GraphicsPath> clip(UgRoundPath(cx - 2.4f, cy - 5.8f, 4.8f, 2.4f, 1.0f));
    g.DrawPath(&pen, clip.get());

    // Clipboard body
    Gdiplus::GraphicsPath board;
    board.AddLine(cx - 2.5f, cy - 4.4f, cx - 3.2f, cy - 4.4f);
    board.AddArc(cx - 4.6f, cy - 4.4f, 2.8f, 2.8f, 180.0f, 90.0f);
    board.AddLine(cx - 4.6f, cy - 3.0f, cx - 4.6f, cy + 4.2f);
    board.AddArc(cx - 4.6f, cy + 2.8f, 2.8f, 2.8f, 90.0f, 90.0f);
    board.AddLine(cx - 3.2f, cy + 5.6f, cx + 3.2f, cy + 5.6f);
    board.AddArc(cx + 1.8f, cy + 2.8f, 2.8f, 2.8f, 0.0f, 90.0f);
    board.AddLine(cx + 4.6f, cy + 4.2f, cx + 4.6f, cy - 3.0f);
    board.AddArc(cx + 1.8f, cy - 4.4f, 2.8f, 2.8f, 270.0f, 90.0f);
    board.AddLine(cx + 3.2f, cy - 4.4f, cx + 2.5f, cy - 4.4f);
    g.DrawPath(&pen, &board);

    // Subtle horizontal text lines on clipboard
    Gdiplus::Pen linePen(col, 1.25f);
    linePen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    g.DrawLine(&linePen, cx - 2.2f, cy + 0.2f, cx + 2.2f, cy + 0.2f);
    g.DrawLine(&linePen, cx - 2.2f, cy + 2.7f, cx + 1.2f, cy + 2.7f);
}

// =============================================================================
// Custom Borderless Matte Dropdown Popup (Smooth Kinetic Scroll + Thin Pill Thumb)
// =============================================================================
namespace {
    constexpr UINT UG_DD_TIMER_ANIM = 8801;
    constexpr int  UG_DD_ITEM_H     = 26;
    constexpr int  UG_DD_PAD_Y      = 5;
    constexpr int  UG_DD_PAD_X      = 4;
    constexpr int  UG_DD_MAX_VIS    = 7;

    struct UgDropdownState {
        HWND hwnd = nullptr;
        HWND combo = nullptr;
        std::vector<std::wstring> items;
        int selected = -1;
        int hovered = -1;
        int width = 186;
        int height = 100;
        float scrollY = 0.0f;
        float targetScrollY = 0.0f;
        float maxScroll = 0.0f;
        bool hasScroll = false;
        bool sbHovered = false;
        bool sbDragging = false;
        float sbDragOffsetY = 0.0f;
        float sbThumbW = 4.0f;
        bool closing = false;
    };

    thread_local HWND t_activeDdPopup = nullptr;
    thread_local HWND t_activeDdCombo = nullptr;
    thread_local HWND t_lastClosedDdCombo = nullptr;
    thread_local ULONGLONG t_lastClosedDdMs = 0;

    void UgDropdownGetThumbRect(const UgDropdownState* st, float& outY, float& outH) {
        const float trackTop = static_cast<float>(UG_DD_PAD_Y + 2);
        const float trackH = std::max(10.0f, static_cast<float>(st->height) - trackTop * 2.0f);
        const float contentH = static_cast<float>(st->items.size()) * static_cast<float>(UG_DD_ITEM_H);
        const float viewH = static_cast<float>(st->height - UG_DD_PAD_Y * 2);
        outH = std::clamp(trackH * (viewH / std::max(1.0f, contentH)), 24.0f, trackH);
        const float frac = (st->maxScroll > 0.5f) ? std::clamp(st->scrollY / st->maxScroll, 0.0f, 1.0f) : 0.0f;
        outY = trackTop + frac * (trackH - outH);
    }

    void UgDropdownClose(UgDropdownState* st, int commitIndex) {
        if (!st || st->closing) return;
        st->closing = true;
        HWND popup = st->hwnd;
        HWND combo = st->combo;
        if (t_activeDdPopup == popup) {
            t_activeDdPopup = nullptr;
            t_activeDdCombo = nullptr;
        }
        t_lastClosedDdCombo = combo;
        t_lastClosedDdMs = GetTickCount64();

        if (commitIndex >= 0 && commitIndex < static_cast<int>(st->items.size()) && combo && IsWindow(combo)) {
            SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(commitIndex), 0);
            HWND parent = GetParent(combo);
            if (parent && IsWindow(parent)) {
                const int ctlId = static_cast<int>(GetWindowLongPtrW(combo, GWLP_ID));
                SendMessageW(parent, WM_COMMAND, MAKEWPARAM(ctlId, CBN_SELCHANGE), reinterpret_cast<LPARAM>(combo));
            }
        }
        if (combo && IsWindow(combo)) {
            InvalidateRect(combo, nullptr, FALSE);
            UpdateWindow(combo);
        }
        if (popup && IsWindow(popup)) {
            DestroyWindow(popup);
        }
    }

    void UgDropdownEnsureVisible(UgDropdownState* st, int idx) {
        if (!st || !st->hasScroll || idx < 0) return;
        const float viewH = static_cast<float>(st->height - UG_DD_PAD_Y * 2);
        const float itemTop = static_cast<float>(idx * UG_DD_ITEM_H);
        const float itemBot = itemTop + static_cast<float>(UG_DD_ITEM_H);
        if (itemTop < st->targetScrollY) st->targetScrollY = itemTop;
        else if (itemBot > st->targetScrollY + viewH) st->targetScrollY = itemBot - viewH;
        st->targetScrollY = std::clamp(st->targetScrollY, 0.0f, st->maxScroll);
        SetTimer(st->hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
    }

    LRESULT CALLBACK UgDropdownWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* st = reinterpret_cast<UgDropdownState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<UgDropdownState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            return TRUE;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && st && !st->closing) {
                UgDropdownClose(st, -1);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (st) st->sbDragging = false;
            return 0;
        case WM_KEYDOWN:
            if (!st) break;
            if (wp == VK_ESCAPE) { UgDropdownClose(st, -1); return 0; }
            if (wp == VK_RETURN) {
                int pick = (st->hovered >= 0) ? st->hovered : st->selected;
                UgDropdownClose(st, pick);
                return 0;
            }
            if (wp == VK_UP || wp == VK_DOWN) {
                int cur = (st->hovered >= 0) ? st->hovered : st->selected;
                int next = std::clamp(cur + (wp == VK_DOWN ? 1 : -1), 0, std::max(0, static_cast<int>(st->items.size()) - 1));
                st->hovered = next;
                UgDropdownEnsureVisible(st, next);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_MOUSEWHEEL: {
            if (!st || !st->hasScroll) return 0;
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            const float step = (static_cast<float>(delta) / 120.0f) * (static_cast<float>(UG_DD_ITEM_H) * 2.35f);
            st->targetScrollY = std::clamp(st->targetScrollY - step, 0.0f, st->maxScroll);
            SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!st) return 0;
            const int mx = GET_X_LPARAM(lp);
            const int my = GET_Y_LPARAM(lp);
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);

            if (st->sbDragging && st->hasScroll) {
                const float trackTop = static_cast<float>(UG_DD_PAD_Y + 2);
                const float trackH = std::max(10.0f, static_cast<float>(st->height) - trackTop * 2.0f);
                float thumbY = 0.0f, thumbH = 24.0f;
                UgDropdownGetThumbRect(st, thumbY, thumbH);
                const float usable = std::max(1.0f, trackH - thumbH);
                const float newTop = static_cast<float>(my) - st->sbDragOffsetY - trackTop;
                const float frac = std::clamp(newTop / usable, 0.0f, 1.0f);
                st->targetScrollY = frac * st->maxScroll;
                st->scrollY = st->targetScrollY;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            const bool inSb = st->hasScroll && (mx >= st->width - 14);
            if (inSb != st->sbHovered) {
                st->sbHovered = inSb;
                SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
            }
            int newHov = -1;
            if (!inSb && mx >= 0 && mx < st->width && my >= UG_DD_PAD_Y && my < st->height - UG_DD_PAD_Y) {
                const float contentY = static_cast<float>(my - UG_DD_PAD_Y) + st->scrollY;
                const int idx = static_cast<int>(std::floor(contentY / static_cast<float>(UG_DD_ITEM_H)));
                if (idx >= 0 && idx < static_cast<int>(st->items.size())) newHov = idx;
            }
            if (newHov != st->hovered) {
                st->hovered = newHov;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (st && !st->sbDragging) {
                bool dirty = false;
                if (st->hovered != -1) { st->hovered = -1; dirty = true; }
                if (st->sbHovered) { st->sbHovered = false; SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr); }
                if (dirty) InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            if (!st) return 0;
            const int mx = GET_X_LPARAM(lp);
            const int my = GET_Y_LPARAM(lp);
            if (st->hasScroll && mx >= st->width - 14) {
                float thumbY = 0.0f, thumbH = 24.0f;
                UgDropdownGetThumbRect(st, thumbY, thumbH);
                if (static_cast<float>(my) >= thumbY && static_cast<float>(my) <= thumbY + thumbH) {
                    st->sbDragOffsetY = static_cast<float>(my) - thumbY;
                } else {
                    const float trackTop = static_cast<float>(UG_DD_PAD_Y + 2);
                    const float trackH = std::max(10.0f, static_cast<float>(st->height) - trackTop * 2.0f);
                    const float usable = std::max(1.0f, trackH - thumbH);
                    const float frac = std::clamp((static_cast<float>(my) - thumbH * 0.5f - trackTop) / usable, 0.0f, 1.0f);
                    st->targetScrollY = frac * st->maxScroll;
                    st->sbDragOffsetY = thumbH * 0.5f;
                    SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
                }
                st->sbDragging = true;
                SetCapture(hwnd);
                SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
                return 0;
            }
            if (mx >= 0 && mx < st->width && my >= UG_DD_PAD_Y && my < st->height - UG_DD_PAD_Y) {
                const float contentY = static_cast<float>(my - UG_DD_PAD_Y) + st->scrollY;
                const int idx = static_cast<int>(std::floor(contentY / static_cast<float>(UG_DD_ITEM_H)));
                if (idx >= 0 && idx < static_cast<int>(st->items.size())) {
                    UgDropdownClose(st, idx);
                    return 0;
                }
            }
            UgDropdownClose(st, -1);
            return 0;
        }
        case WM_LBUTTONUP:
            if (st && st->sbDragging) {
                st->sbDragging = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                SetTimer(hwnd, UG_DD_TIMER_ANIM, 8, nullptr);
            }
            return 0;
        case WM_TIMER:
            if (wp == UG_DD_TIMER_ANIM && st) {
                bool active = false;
                const float diff = st->targetScrollY - st->scrollY;
                if (std::abs(diff) > 0.25f) {
                    st->scrollY += diff * 0.24f;
                    active = true;
                } else {
                    st->scrollY = st->targetScrollY;
                }
                const float targetW = (st->sbHovered || st->sbDragging) ? 5.6f : 3.6f;
                const float wDiff = targetW - st->sbThumbW;
                if (std::abs(wDiff) > 0.05f) {
                    st->sbThumbW += wDiff * 0.28f;
                    active = true;
                } else {
                    st->sbThumbW = targetW;
                }
                if (!active) KillTimer(hwnd, UG_DD_TIMER_ANIM);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_PAINT:
            if (!st) break;
            UgPaintBuffered(hwnd, [&](HDC dc) {
                Gdiplus::Graphics g(dc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

                // Matte popup surface (distinct from field/card, clean borderless dark/light)
                Gdiplus::Color bgCol = g_ugTheme.dark
                    ? Gdiplus::Color(255, 22, 22, 25)
                    : Gdiplus::Color(255, 252, 252, 255);
                Gdiplus::SolidBrush bgBr(bgCol);
                g.FillRectangle(&bgBr, 0, 0, st->width, st->height);

                // Subtle 1px tonal edge so popup separates cleanly from the card underneath
                std::unique_ptr<Gdiplus::GraphicsPath> edge(UgRoundPath(0.5f, 0.5f, static_cast<float>(st->width) - 1.0f, static_cast<float>(st->height) - 1.0f, 10.0f));
                Gdiplus::Pen edgePen(g_ugTheme.dark ? Gdiplus::Color(255, 38, 38, 44) : Gdiplus::Color(255, 222, 222, 230), 1.0f);
                g.DrawPath(&edgePen, edge.get());

                // Clip items inside vertical padding
                const float itemX = static_cast<float>(UG_DD_PAD_X);
                const float itemW = static_cast<float>(st->width - UG_DD_PAD_X * 2 - (st->hasScroll ? 10 : 0));
                {
                    Gdiplus::RectF clipRect(0.0f, static_cast<float>(UG_DD_PAD_Y), static_cast<float>(st->width), static_cast<float>(st->height - UG_DD_PAD_Y * 2));
                    Gdiplus::GraphicsState saved = g.Save();
                    g.SetClip(clipRect);
                    for (int i = 0; i < static_cast<int>(st->items.size()); ++i) {
                        const float iy = static_cast<float>(UG_DD_PAD_Y) + static_cast<float>(i * UG_DD_ITEM_H) - st->scrollY;
                        if (iy + UG_DD_ITEM_H < UG_DD_PAD_Y || iy > st->height - UG_DD_PAD_Y) continue;
                        const bool isSel = (i == st->selected);
                        const bool isHov = (i == st->hovered);
                        if (isSel || isHov) {
                            std::unique_ptr<Gdiplus::GraphicsPath> rowP(UgRoundPath(itemX, iy + 1.0f, itemW, static_cast<float>(UG_DD_ITEM_H) - 2.0f, 6.0f));
                            Gdiplus::Color fillC = isHov
                                ? (g_ugTheme.dark ? Gdiplus::Color(255, 46, 46, 53) : Gdiplus::Color(255, 228, 228, 236))
                                : UgColor(g_ugTheme.listSel);
                            Gdiplus::SolidBrush rowBr(fillC);
                            g.FillPath(&rowBr, rowP.get());
                        }
                    }
                    g.Restore(saved);
                }

                // Draw item text with the exact same 15px GDI Segoe UI font & x=10 left offset as the ComboBox header
                {
                    static HFONT s_ddFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    const int savedDc = SaveDC(dc);
                    IntersectClipRect(dc, 0, UG_DD_PAD_Y, st->width, st->height - UG_DD_PAD_Y);
                    SetBkMode(dc, TRANSPARENT);
                    HGDIOBJ oldF = s_ddFont ? SelectObject(dc, s_ddFont) : nullptr;
                    const LONG rightEdge = static_cast<LONG>(itemX + itemW - 6.0f);
                    for (int i = 0; i < static_cast<int>(st->items.size()); ++i) {
                        const int iy = static_cast<int>(std::lround(static_cast<float>(UG_DD_PAD_Y) + static_cast<float>(i * UG_DD_ITEM_H) - st->scrollY));
                        if (iy + UG_DD_ITEM_H < UG_DD_PAD_Y || iy > st->height - UG_DD_PAD_Y) continue;
                        const bool isSel = (i == st->selected);
                        const bool isHov = (i == st->hovered);
                        SetTextColor(dc, (isSel || isHov) ? g_ugTheme.textStrong : g_ugTheme.text);
                        RECT textRc{ 10, iy, rightEdge, iy + UG_DD_ITEM_H };
                        DrawTextW(dc, st->items[i].c_str(), -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                    }
                    if (oldF) SelectObject(dc, oldF);
                    RestoreDC(dc, savedDc);
                }

                // Sleek arrow-less rounded pill scrollbar thumb on the right
                if (st->hasScroll) {
                    float thumbY = 0.0f, thumbH = 24.0f;
                    UgDropdownGetThumbRect(st, thumbY, thumbH);
                    const float tw = st->sbThumbW;
                    const float tx = static_cast<float>(st->width) - 5.0f - tw * 0.5f;
                    std::unique_ptr<Gdiplus::GraphicsPath> thumbP(UgRoundPath(tx, thumbY, tw, thumbH, tw * 0.5f));
                    Gdiplus::Color thumbCol = (st->sbHovered || st->sbDragging)
                        ? (g_ugTheme.dark ? Gdiplus::Color(210, 175, 175, 188) : Gdiplus::Color(210, 110, 110, 122))
                        : (g_ugTheme.dark ? Gdiplus::Color(120, 130, 130, 144) : Gdiplus::Color(115, 130, 130, 144));
                    Gdiplus::SolidBrush thumbBr(thumbCol);
                    g.FillPath(&thumbBr, thumbP.get());
                }
            });
            return 0;
        case WM_NCDESTROY:
            if (st) {
                KillTimer(hwnd, UG_DD_TIMER_ANIM);
                if (t_activeDdPopup == hwnd) { t_activeDdPopup = nullptr; t_activeDdCombo = nullptr; }
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                delete st;
            }
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool UgIsDropdownOpen(HWND combo) {
    return combo && t_activeDdCombo == combo && t_activeDdPopup && IsWindow(t_activeDdPopup);
}

void UgOpenCustomDropdown(HWND combo) {
    if (!combo || !IsWindow(combo)) return;

    // Clicking the same combo while open (or right after WA_INACTIVE closed it) toggles it closed.
    if (t_activeDdPopup && IsWindow(t_activeDdPopup)) {
        const bool same = (t_activeDdCombo == combo);
        DestroyWindow(t_activeDdPopup);
        t_activeDdPopup = nullptr;
        t_activeDdCombo = nullptr;
        if (same) return;
    }
    if (t_lastClosedDdCombo == combo && (GetTickCount64() - t_lastClosedDdMs) < 180) {
        t_lastClosedDdCombo = nullptr;
        return;
    }

    const int count = static_cast<int>(SendMessageW(combo, CB_GETCOUNT, 0, 0));
    if (count <= 0) return;

    static std::once_flag s_regFlag;
    std::call_once(s_regFlag, []() {
        WNDCLASSW wc{};
        wc.lpfnWndProc = UgDropdownWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"UgMatteDropdownPopup";
        RegisterClassW(&wc);
    });

    auto* st = new UgDropdownState();
    st->combo = combo;
    st->selected = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    st->items.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const LRESULT len = SendMessageW(combo, CB_GETLBTEXTLEN, static_cast<WPARAM>(i), 0);
        if (len <= 0) { st->items.push_back(L""); continue; }
        std::wstring s(static_cast<size_t>(len) + 1, L'\0');
        SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(s.data()));
        s.resize(static_cast<size_t>(len));
        st->items.push_back(std::move(s));
    }

    RECT cmbRc{};
    GetWindowRect(combo, &cmbRc);
    const int visCount = std::min(count, UG_DD_MAX_VIS);
    st->width  = std::max(186, static_cast<int>(cmbRc.right - cmbRc.left));
    st->height = visCount * UG_DD_ITEM_H + UG_DD_PAD_Y * 2;
    const float contentH = static_cast<float>(count * UG_DD_ITEM_H);
    const float viewH = static_cast<float>(visCount * UG_DD_ITEM_H);
    st->maxScroll = std::max(0.0f, contentH - viewH);
    st->hasScroll = (st->maxScroll > 0.5f);

    if (st->hasScroll && st->selected >= 0) {
        const float ideal = static_cast<float>(st->selected * UG_DD_ITEM_H) - (viewH - static_cast<float>(UG_DD_ITEM_H)) * 0.5f;
        st->scrollY = st->targetScrollY = std::clamp(ideal, 0.0f, st->maxScroll);
    }

    int px = cmbRc.left;
    int py = cmbRc.top + UgUi::RowH + 4;
    const int scrW = GetSystemMetrics(SM_CXSCREEN);
    const int scrH = GetSystemMetrics(SM_CYSCREEN);
    if (px + st->width > scrW - 8) px = std::max(8, scrW - st->width - 8);
    if (py + st->height > scrH - 8) py = std::max<int>(8, static_cast<int>(cmbRc.top) - st->height - 4);

    HWND owner = g_hostWindow ? g_hostWindow : GetParent(combo);
    HWND popup = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"UgMatteDropdownPopup", L"",
        WS_POPUP | WS_CLIPSIBLINGS,
        px, py, st->width, st->height,
        owner, nullptr, GetModuleHandleW(nullptr), st);
    if (!popup) { delete st; return; }

    t_activeDdPopup = popup;
    t_activeDdCombo = combo;
    ApplyCaptureAffinity(popup);
    UgApplyMatteWindowChrome(popup, g_ugTheme.dark);
    HRGN rgn = CreateRoundRectRgn(0, 0, st->width + 1, st->height + 1, 20, 20);
    if (rgn && !SetWindowRgn(popup, rgn, FALSE)) DeleteObject(rgn);

    InvalidateRect(combo, nullptr, FALSE);
    UpdateWindow(combo);
    ShowWindow(popup, SW_SHOW);
    SetForegroundWindow(popup);
    SetFocus(popup);
    UpdateWindow(popup);
}

Gdiplus::GraphicsPath* UgRoundPath(float x, float y, float w, float h, float r) {
    auto* p = new Gdiplus::GraphicsPath();
    const float d = std::min(r * 2.0f, std::min(w, h));
    p->AddArc(x, y, d, d, 180.0f, 90.0f);
    p->AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    p->AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    p->AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    p->CloseFigure();
    return p;
}

Gdiplus::Color UgColor(COLORREF c) {
    return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}

// Section card — calm 15px matte container surface (distinct from 7px inputs & 9px buttons)
void UgDrawCard(Gdiplus::Graphics& g, int x, int y, int w, int h) {
    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    std::unique_ptr<Gdiplus::GraphicsPath> p(UgRoundPath(fx, fy, fw, fh, 15.0f));
    Gdiplus::SolidBrush fill(UgColor(UG_CLR_CARD));
    g.FillPath(&fill, p.get());
}

// Input field / segmented track — compact 7px matte recessed surface
void UgDrawField(Gdiplus::Graphics& g, int x, int y, int w, int h, float r) {
    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    const float rad = (r == 8.0f) ? 7.0f : r;
    std::unique_ptr<Gdiplus::GraphicsPath> p(UgRoundPath(fx, fy, fw, fh, rad));
    Gdiplus::SolidBrush fill(UgColor(UG_CLR_FIELD));
    g.FillPath(&fill, p.get());
}

// Sub-card (Clicker rules) — subtle borderless tonal block
void UgDrawOutline(Gdiplus::Graphics& g, int x, int y, int w, int h, float r) {
    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    std::unique_ptr<Gdiplus::GraphicsPath> p(UgRoundPath(fx, fy, fw, fh, r));
    Gdiplus::SolidBrush fill(g_ugTheme.dark
        ? Gdiplus::Color(255, 20, 20, 23)
        : Gdiplus::Color(255, 244, 244, 248));
    g.FillPath(&fill, p.get());
}

// Small muted caption (section title). Text must already be upper case.
void UgDrawCaption(Gdiplus::Graphics& g, int x, int y, const wchar_t* text) {
    Gdiplus::Font font(L"Segoe UI", 10.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(UgColor(UG_CLR_MUTED));
    Gdiplus::StringFormat sf;
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    g.DrawString(text, -1, &font, Gdiplus::RectF((float)x, (float)y, 220.0f, (float)UgUi::CapH), &sf, &brush);
}

// Muted right-aligned unit text drawn inside a field (e.g. "ms").
void UgDrawUnit(Gdiplus::Graphics& g, int fieldX, int fieldY, int fieldW, const wchar_t* text) {
    Gdiplus::Font font(L"Segoe UI", 11.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(UgColor(UG_CLR_MUTED));
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentFar);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    g.DrawString(text, -1, &font, Gdiplus::RectF((float)(fieldX + fieldW - 28), (float)fieldY, 22.0f, (float)UgUi::RowH), &sf, &brush);
}

Gdiplus::Color UgLerpColor(const Gdiplus::Color& a, const Gdiplus::Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto mix = [t](int x, int y) { return static_cast<BYTE>(x + (y - x) * t + 0.5f); };
    return Gdiplus::Color(mix(a.GetA(), b.GetA()), mix(a.GetR(), b.GetR()), mix(a.GetG(), b.GetG()), mix(a.GetB(), b.GetB()));
}

// Renders a window's WM_PAINT into an off-screen bitmap and copies only the invalid part to the screen.

std::filesystem::path GetSharedConfigDirW() {
    // Resolve the configuration directory exactly once per process.
    // The old implementation re-tested writability on every call and could
    // silently switch between <exe>\Config and LocalAppData. That meant the
    // UI could load one ClickPreset.ini and later save another one, making
    // presets appear to vanish between launches. Prefer the Config folder
    // beside the executable whenever it exists or can be created. If Windows
    // genuinely prevents creating that folder, use one stable LocalAppData
    // fallback for the entire process; never switch paths after startup.
    static const std::filesystem::path cachedConfigDir = []() -> std::filesystem::path {
        wchar_t exePath[32768]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
        if (len == 0 || len >= std::size(exePath)) return {};

        const std::filesystem::path besideExe = std::filesystem::path(exePath).parent_path() / L"Config";
        std::error_code ec;
        if (std::filesystem::exists(besideExe, ec) && !ec) return besideExe;

        ec.clear();
        std::filesystem::create_directories(besideExe, ec);
        if (!ec && std::filesystem::exists(besideExe, ec) && !ec) return besideExe;

        wchar_t localAppData[32768]{};
        const DWORD envLen = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData,
                                                      static_cast<DWORD>(std::size(localAppData)));
        if (envLen == 0 || envLen >= std::size(localAppData)) return {};
        const std::filesystem::path fallback = std::filesystem::path(localAppData) / L"Macro Studio" / L"Config";
        ec.clear();
        std::filesystem::create_directories(fallback, ec);
        if (!ec && std::filesystem::exists(fallback, ec) && !ec) return fallback;
        return {};
    }();
    return cachedConfigDir;
}

// Shared General.ini stores one independent section per module. Updating one
// section preserves all other modules' settings.
static std::mutex g_generalIniMutex;
std::filesystem::path GetGeneralIniPath() {
    const auto dir = GetSharedConfigDirW();
    return dir.empty() ? std::filesystem::path{} : dir / L"General.ini";
}
std::vector<std::pair<std::string, std::string>> ReadGeneralIniSection(const std::string& sectionName) {
    std::vector<std::pair<std::string, std::string>> values;
    std::lock_guard<std::mutex> lock(g_generalIniMutex);
    const auto path = GetGeneralIniPath();
    std::ifstream in(path, std::ios::binary);
    if (!in) return values;
    std::string line;
    bool inSection = false;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF)
            line.erase(0, 3);
        if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            std::string currentSection = line.substr(1, line.size() - 2);
            auto trimSection = [](std::string& value) {
                const size_t first = value.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) { value.clear(); return; }
                const size_t last = value.find_last_not_of(" \t\r\n");
                value = value.substr(first, last - first + 1);
            };
            trimSection(currentSection);
            std::string requested = sectionName;
            trimSection(requested);
            auto equalNoCase = [](const std::string& a, const std::string& b) {
                if (a.size() != b.size()) return false;
                for (size_t i = 0; i < a.size(); ++i)
                    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
                return true;
            };
            inSection = equalNoCase(currentSection, requested) ||
                        (equalNoCase(requested, "Click") && equalNoCase(currentSection, "Clicker"));
            continue;
        }
        if (!inSection || line.empty() || line[0] == ';' || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            std::string key = line.substr(0, eq);
            std::string value = line.substr(eq + 1);
            auto trim = [](std::string& v) {
                const size_t first = v.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) { v.clear(); return; }
                const size_t last = v.find_last_not_of(" \t\r\n");
                v = v.substr(first, last - first + 1);
            };
            trim(key); trim(value);
            values.push_back({ std::move(key), std::move(value) });
        }
    }
    return values;
}
bool WriteGeneralIniSection(const std::string& sectionName,
                                   const std::vector<std::pair<std::string, std::string>>& values) {
    std::lock_guard<std::mutex> lock(g_generalIniMutex);
    const auto path = GetGeneralIniPath();
    if (path.empty()) return false;

    std::map<std::string, std::vector<std::string>> sections;
    {
        std::error_code existsEc;
        const bool existed = std::filesystem::exists(path, existsEc);
        if (existsEc) return false;
        std::ifstream in(path, std::ios::binary);
        if (existed && !in.is_open()) return false;
        std::string line, current;
        while (std::getline(in, line)) {
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF)
                line.erase(0, 3);
            if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
                current = line.substr(1, line.size() - 2);
                const size_t first = current.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) current.clear();
                else {
                    const size_t last = current.find_last_not_of(" \t\r\n");
                    current = current.substr(first, last - first + 1);
                }
                for (char& c : current) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (current == "clicker") current = "click";
                else if (current == "global") current = "Global";
                else if (current == "gear") current = "Gear";
                else if (current == "warm") current = "Warm";
                else if (current == "click") current = "Click";
                continue;
            }
            if (current == "Global" || current == "Gear" ||
                     current == "Warm" || current == "Click")
                sections[current].push_back(line);
        }
        if (in.bad()) return false;
    }

    auto& target = sections[sectionName == "Clicker" ? "Click" : sectionName];
    if (sectionName == "Gear") {
        target.erase(std::remove_if(target.begin(), target.end(), [](const std::string& line) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) return false;
            std::string key = line.substr(0, eq);
            std::string normalized;
            for (unsigned char c : key)
                if (std::isalnum(c)) normalized.push_back(static_cast<char>(std::tolower(c)));
            // Remove legacy aliases and duplicates so a stale alias cannot be
            // read after the newly written canonical key on the next launch.
            return normalized == "lastgearpreset" || normalized == "lastlamppreset" ||
                   normalized == "lastpreset" || normalized == "lastneedlepreset" ||
                   normalized == "clickduration" || normalized == "clickdurationms" ||
                   normalized == "keyholdduration" || normalized == "stucklampwait" ||
                   normalized == "stucklampwaitms" || normalized == "stucklamptimeoutms";
        }), target.end());
    }
    // Several parts of Gear persist independently. Merge by key, then write the
    // Gear keys in the stable order used by the user's General.ini layout.
    for (const auto& kv : values) {
        bool replaced = false;
        for (auto& line : target) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string existingKey = line.substr(0, eq);
            const size_t first = existingKey.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) continue;
            const size_t last = existingKey.find_last_not_of(" \t\r\n");
            existingKey = existingKey.substr(first, last - first + 1);
            if (existingKey == kv.first) {
                line = kv.first + " = " + kv.second;
                replaced = true;
                break;
            }
        }
        if (!replaced) target.push_back(kv.first + " = " + kv.second);
    }

    if (sectionName == "Global" && !target.empty()) {
        const std::vector<std::string> globalOrder = { "HideShowHotkey", "Theme" };
        auto keyOf = [](const std::string& line) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) return std::string{};
            std::string key = line.substr(0, eq);
            const size_t a = key.find_first_not_of(" \t\r\n");
            if (a == std::string::npos) return std::string{};
            const size_t b = key.find_last_not_of(" \t\r\n");
            return key.substr(a, b - a + 1);
        };
        std::stable_sort(target.begin(), target.end(), [&](const std::string& a, const std::string& b) {
            const std::string ka = keyOf(a), kb = keyOf(b);
            auto rank = [&](const std::string& k) {
                auto it = std::find(globalOrder.begin(), globalOrder.end(), k);
                return it == globalOrder.end() ? static_cast<int>(globalOrder.size()) : static_cast<int>(it - globalOrder.begin());
            };
            return rank(ka) < rank(kb);
        });
    }

    if ((sectionName == "Gear" || sectionName == "Clicker") && !target.empty()) {
        const std::vector<std::string> gearOrder = {
            "RunStopHotkey", "QuikEditHotkey", "GearShiftHotkey", "StartSnipHotkey",
            "LastAreaLampPreset", "LastGearLampPreset", "LastAreaNeedlePreset",
            "LastGearNeedlePreset", "LastGearMode", "ClickDuration", "StuckLampWait"
        };
        auto keyOf = [](const std::string& line) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) return std::string{};
            std::string key = line.substr(0, eq);
            const size_t a = key.find_first_not_of(" \t\r\n");
            if (a == std::string::npos) return std::string{};
            const size_t b = key.find_last_not_of(" \t\r\n");
            return key.substr(a, b-a+1);
        };
        std::stable_sort(target.begin(), target.end(), [&](const std::string& a, const std::string& b) {
            const std::string ka = keyOf(a), kb = keyOf(b);
            auto rank = [&](const std::string& k) {
                auto it = std::find(gearOrder.begin(), gearOrder.end(), k);
                return it == gearOrder.end() ? static_cast<int>(gearOrder.size()) : static_cast<int>(it-gearOrder.begin());
            };
            return rank(ka) < rank(kb);
        });
        std::set<std::string> seen;
        target.erase(std::remove_if(target.begin(), target.end(), [&](const std::string& line) {
            const std::string key = keyOf(line);
            return !key.empty() && !seen.insert(key).second;
        }), target.end());
    }

    std::vector<std::string> lines;
    const std::vector<std::string> canonical = { "Global", "Gear", "Warm", "Click" };
    for (const auto& name : canonical) {
        auto it = sections.find(name);
        if (it == sections.end()) continue;
        while (!lines.empty() && lines.back().empty()) lines.pop_back();
        if (!lines.empty()) lines.push_back("");
        lines.push_back("[" + name + "]");
        lines.insert(lines.end(), it->second.begin(), it->second.end());
        sections.erase(it);
    }
    for (const auto& entry : sections) {
        while (!lines.empty() && lines.back().empty()) lines.pop_back();
        if (!lines.empty()) lines.push_back("");
        lines.push_back("[" + entry.first + "]");
        lines.insert(lines.end(), entry.second.begin(), entry.second.end());
    }

    const auto temp = path.parent_path() / (path.filename().wstring() + L".tmp");
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (const auto& line : lines) out << line << "\n";
    out.flush();
    if (!out) return false;
    out.close();
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}
// Normalize only the leading class designator; preserve the remainder verbatim.
std::wstring NormalizeClassPresetNameW(const std::wstring& name) {
    struct Mapping { const wchar_t* token; wchar_t letter; };
    static const Mapping map[] = {
        {L"КЬЮ",L'Q'}, {L"КУ",L'Q'}, {L"ЭН",L'N'}, {L"ЭР",L'R'},
        {L"АШ",L'H'}, {L"ЭС",L'S'}, {L"ЕС",L'S'},
        {L"А",L'A'}, {L"Б",L'B'}, {L"В",L'B'}, {L"С",L'C'}, {L"Д",L'D'},
        {L"Е",L'E'}, {L"Ё",L'E'}, {L"Ф",L'F'}, {L"Г",L'G'}, {L"Х",L'H'},
        {L"И",L'I'}, {L"Й",L'I'}, {L"Ж",L'J'}, {L"К",L'K'}, {L"Л",L'L'},
        {L"М",L'M'}, {L"Н",L'H'}, {L"П",L'P'}, {L"Р",L'P'}, {L"Т",L'T'}
    };
    std::wstring upper; upper.reserve(name.size());
    for (wchar_t c : name) { if(c>=L'a'&&c<=L'z')c-=32;else if(c>=L'а'&&c<=L'я')c-=32;else if(c==L'ё')c=L'Ё';upper.push_back(c); }
    for (const auto& m : map) {
        const size_t n = wcslen(m.token);
        if (upper.size() >= n && upper.compare(0, n, m.token) == 0)
            return std::wstring(1, m.letter) + name.substr(n);
    }
    return name;
}
bool ComparePresetNamesW(const std::wstring& a, const std::wstring& b) {
    const std::wstring na = NormalizeClassPresetNameW(a), nb = NormalizeClassPresetNameW(b);
    const int cmp = _wcsicmp(na.c_str(), nb.c_str());
    if (cmp != 0) return cmp < 0;
    return _wcsicmp(a.c_str(), b.c_str()) < 0;
}


bool UgLoadThemeFromDisk() {
    try {
        for (const auto& kv : ReadGeneralIniSection("Global")) {
            std::string key;
            for (unsigned char c : kv.first)
                if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
            if (key == "theme") {
                std::string val;
                for (unsigned char c : kv.second)
                    if (std::isalpha(c)) val.push_back(static_cast<char>(std::tolower(c)));
                if (val == "light") return false;
                if (val == "dark") return true;
            }
        }
        // One-time migration from legacy Theme.txt if General.ini does not have Theme yet
        const auto legacyThemeFile = GetSharedConfigDirW() / L"Gear" / L"Theme.txt";
        std::ifstream in(legacyThemeFile);
        std::string line;
        if (in && std::getline(in, line)) {
            in.close();
            const bool isDark = (line.find("Light") == std::string::npos);
            UgSaveThemeToDisk(isDark);
            return isDark;
        }
    } catch (...) {}
    return true;
}

void UgSaveThemeToDisk(bool dark) {
    try {
        if (WriteGeneralIniSection("Global", { { "Theme", dark ? "Dark" : "Light" } })) {
            std::error_code ec;
            std::filesystem::remove(GetSharedConfigDirW() / L"Gear" / L"Theme.txt", ec);
        }
    } catch (...) {}
}
