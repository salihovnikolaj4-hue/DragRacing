#include "WarmUp.h"

namespace WarmUpModule {
#ifndef NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#if defined(_MSC_VER)
#else
#endif
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#pragma comment(linker, "/manifestUAC:\"level='requireAdministrator' uiAccess='false'\"")

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "uxtheme.lib")

using namespace Gdiplus;

#ifndef WU_WDA_EXCLUDEFROMCAPTURE
#define WU_WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace app {

// -----------------------------------------------------------------------------
// Constants / Colors & IDs
// -----------------------------------------------------------------------------
constexpr wchar_t kMainClass[]   = L"StealthMacroStudio.Main";
constexpr wchar_t kEditorClass[] = L"StealthMacroStudio.Editor";


const DWORD WND_STYLE    = WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
const DWORD WND_EX_STYLE = 0;
const DWORD EDITOR_WND_STYLE = WS_POPUP | WS_MINIMIZEBOX;
const DWORD EDITOR_WND_EX_STYLE = WS_EX_TOOLWINDOW | WS_EX_TOPMOST;

constexpr int MAIN_W = 320;
constexpr int MAIN_H = 260;

constexpr int HOTKEY_PLAY_ID   = 5001;
constexpr int HOTKEY_RECORD_ID = 5003;

constexpr UINT WM_APP_START_RECORD      = WM_APP + 10;
constexpr UINT WM_APP_PLAYBACK_FINISHED = WM_APP + 11;
constexpr UINT WM_APP_HOTKEY            = WM_APP + 21;

constexpr UINT CTRL_PICKER        = 1002;
constexpr UINT BTN_NEW            = 1003;
constexpr UINT BTN_RENAME         = 1004;
constexpr UINT BTN_DELETE         = 1005;
constexpr UINT BTN_EDIT           = 1009;
constexpr UINT ID_EDT_NEW_PRESET  = 1010;
constexpr UINT ID_BTN_CLOSE       = 1011;
constexpr UINT ID_BTN_MINIMIZE    = 1012;

constexpr UINT ID_EDITOR_SAVE     = 1201;
constexpr UINT ID_EDITOR_CLOSE    = 1202;

constexpr int IDI_APPICON = 101;
constexpr ULONG_PTR kAppInputTag = 0x4D414352;
// Distinct marker for synthetic key events emitted by Gear. Warm ignores only these.

// -----------------------------------------------------------------------------
// Data structures
// -----------------------------------------------------------------------------
enum class StepType { KeyDown, KeyUp, MouseDown, MouseUp, LoopStart, LoopEnd };

struct Step {
    StepType type = StepType::KeyDown;
    UINT code = 0;             
    LONG x = 0;
    LONG y = 0;
    double delayAfterMs = 0.0; 
    std::uint64_t timestampUs = 0;
};

struct Preset {
    std::wstring name;
    std::vector<Step> steps;
};

struct PlaybackSession {
    std::vector<Step> steps;
    std::atomic<bool> stop{false};
    HANDLE wakeEvent = nullptr;
    std::mutex inputMutex;
    std::array<bool, 256> heldKeys{};
    std::array<bool, 3> heldMouse{};
};

struct EditorState {
    HWND hwnd = nullptr;
    HWND edit = nullptr;
    HWND btnSave = nullptr;
    HWND btnClose = nullptr;
    size_t presetIndex = 0;
    bool finished = false;
    bool accepted = false;
    HFONT font = nullptr;
    HFONT boldFont = nullptr;
    std::vector<Step> result;
};

// -----------------------------------------------------------------------------
// Globals
// -----------------------------------------------------------------------------
HINSTANCE g_hInst = nullptr;
HWND g_main = nullptr;
HWND g_picker = nullptr;
HWND g_edtNewPreset = nullptr;
HWND g_lblDelPreset = nullptr;
HWND g_btnNew = nullptr;
HWND g_btnRename = nullptr;
HWND g_btnDelete = nullptr;
HWND g_btnHotkeyPlay = nullptr;
HWND g_btnRecord = nullptr;
HWND g_btnEdit = nullptr;
HWND g_lblSteps = nullptr;
HWND g_lblHint = nullptr;
HWND g_btnClose = nullptr;
HWND g_btnMinimize = nullptr;

// Embedded WARM steps editor (kept inside the single main window).
HWND g_stepsEdit = nullptr;
HWND g_stepsSave = nullptr;
HWND g_stepsClose = nullptr;
bool g_stepsEditorOpen = false;
size_t g_stepsEditorPresetIndex = 0;
constexpr int WARM_EDITOR_HEIGHT = 200; // additional height below the normal WARM page
constexpr int WARM_EDITOR_TEXT_TOP = 195;
constexpr int WARM_EDITOR_TEXT_HEIGHT = 192;
constexpr int WARM_EDITOR_TEXT_LEFT = 33;
constexpr int WARM_EDITOR_TEXT_WIDTH = 254;
constexpr int WARM_EDITOR_PANEL_TOP = 154;   // top of the "Macro" card, which grows while editing
constexpr int WARM_EDITOR_PANEL_BOTTOM = WARM_EDITOR_TEXT_TOP + WARM_EDITOR_TEXT_HEIGHT + 5;

HWND g_lblRecord = nullptr;
HWND g_lblPlay = nullptr;
HWND g_lblStatus = nullptr;

bool g_CreatingPreset = false;
bool g_RenamingPreset = false;
bool g_DeletingPreset = false;
bool g_ComboPresetOpen = false;

ULONG_PTR g_gdiplusToken = 0;
HBRUSH g_hBgBrush = nullptr;
HBRUSH g_hEditBgBrush = nullptr;
HBRUSH g_hCardBrush = nullptr;
HFONT  g_hFont = nullptr;
HFONT  g_hBoldFont = nullptr;
HFONT  g_hSmallFont = nullptr;
HFONT  g_hHotkeyFont = nullptr;

HWND g_HoveredBtn = nullptr;
HWND g_HoveredComboChevron = nullptr;

std::vector<Preset> g_presets;
size_t g_activePreset = 0;
std::mutex g_stateMutex;

UINT g_playHotkey = VK_F9;
UINT g_recordHotkey = VK_F8;
std::atomic<ListenTarget> g_listenTarget{ListenTarget::None};
std::atomic<ListenTarget> g_pendingHotkeyTarget{ListenTarget::None};
UINT g_pendingHotkeyVk = 0;
UINT g_pendingHotkeyOldVk = 0;
std::recursive_mutex g_hotkeyMutex;

std::atomic<UINT> g_atomicPlayVk{VK_F9};
std::atomic<UINT> g_atomicRecVk{VK_F8};

void SyncAtomicHotkeys() {
    g_atomicPlayVk.store(g_playHotkey, std::memory_order_relaxed);
    g_atomicRecVk.store(g_recordHotkey, std::memory_order_relaxed);
}

HHOOK g_keyboardHook = nullptr;
HHOOK g_mouseHook = nullptr;
std::atomic<bool> g_recording{false};
std::mutex g_recordMutex;
std::uint64_t g_recordStartUs = 0;
std::vector<Step> g_recordedSteps;
std::array<bool, 256> g_recordKeys{};
std::array<bool, 3> g_recordMouse{};

std::mutex g_playMutex;
std::shared_ptr<PlaybackSession> g_playSession;
std::atomic<bool> g_playbackRunning{false};

std::filesystem::path g_appDir;
std::filesystem::path g_configPath;
std::atomic<bool> g_warmConfigWriteAllowed{ true };

// Lock-free Event Buffer for Recording Worker
struct RawInputEvent {
    bool isMouse;
    UINT message;
    UINT vkCode;
    DWORD flags;
    LONG x;
    LONG y;
    std::uint64_t timestampUs;
};

constexpr size_t EVENT_BUFFER_SIZE = 65536;
struct EventRingBuffer {
    RawInputEvent buffer[EVENT_BUFFER_SIZE];
    std::atomic<size_t> head{0};
    std::atomic<size_t> tail{0};

    void reset() {
        head.store(0, std::memory_order_relaxed);
        tail.store(0, std::memory_order_relaxed);
    }

    bool push(const RawInputEvent& ev) {
        size_t current_tail = tail.load(std::memory_order_relaxed);
        size_t next_tail = (current_tail + 1) % EVENT_BUFFER_SIZE;
        if (next_tail != head.load(std::memory_order_acquire)) {
            buffer[current_tail] = ev;
            tail.store(next_tail, std::memory_order_release);
            return true;
        }
        return false;
    }

    bool pop(RawInputEvent& ev) {
        size_t current_head = head.load(std::memory_order_relaxed);
        if (current_head == tail.load(std::memory_order_acquire)) return false;
        ev = buffer[current_head];
        head.store((current_head + 1) % EVENT_BUFFER_SIZE, std::memory_order_release);
        return true;
    }
};

EventRingBuffer g_eventBuffer;
std::atomic<bool> g_recordWorkerRunning{false};
std::thread g_recordWorkerThread;

// -----------------------------------------------------------------------------
// Forward declarations
// -----------------------------------------------------------------------------
void LayoutMainControls();
void RefreshMainText();
void CancelPresetAction();
void SetButtonText(HWND hwnd, const std::wstring& text);
bool SaveConfig();

// -----------------------------------------------------------------------------
// GDI+ Graphics Path Helper
// -----------------------------------------------------------------------------
GraphicsPath* CreateRoundRectPath(float x, float y, float width, float height, float radius) {
    GraphicsPath* path = new GraphicsPath();
    float d = radius * 2.0f;
    if (d > width) d = width;
    if (d > height) d = height;
    path->AddArc(x, y, d, d, 180.0f, 90.0f);
    path->AddArc(x + width - d, y, d, d, 270.0f, 90.0f);
    path->AddArc(x + width - d, y + height - d, d, d, 0.0f, 90.0f);
    path->AddArc(x, y + height - d, d, d, 90.0f, 90.0f);
    path->CloseFigure();
    return path;
}

// -----------------------------------------------------------------------------
// Subclassing & Custom Controls (Buttons, ComboBox, Edit)
// -----------------------------------------------------------------------------
WNDPROC g_OldEditProc = nullptr;
WNDPROC g_OldComboProc = nullptr;
WNDPROC g_OldButtonProc = nullptr;

LRESULT CALLBACK EditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SETCURSOR) {
        SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
        return TRUE;
    }
    // Match the GEAR editor: suppress the native non-client border so the
    // rounded preset frame remains the only visible outline in WARM.
    if (msg == WM_NCPAINT) {
        return 0;
    }
    if (hWnd == g_stepsEdit && msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
        SendMessageW(g_main, WM_COMMAND, MAKEWPARAM(ID_EDITOR_CLOSE, BN_CLICKED), reinterpret_cast<LPARAM>(g_stepsClose));
        return 0;
    }
    if (hWnd == g_edtNewPreset) {
        if (msg == WM_KEYDOWN) {
            if (wParam == VK_RETURN) {
                SendMessageW(g_main, WM_COMMAND, MAKEWPARAM(BTN_RENAME, BN_CLICKED), reinterpret_cast<LPARAM>(g_btnRename));
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                SendMessageW(g_main, WM_COMMAND, MAKEWPARAM(BTN_NEW, BN_CLICKED), reinterpret_cast<LPARAM>(g_btnNew));
                return 0;
            }
        }
    }
    LRESULT res = CallWindowProcW(g_OldEditProc, hWnd, msg, wParam, lParam);
    if (msg == WM_KEYDOWN || msg == WM_CHAR || msg == WM_KEYUP) {
        CURSORINFO ci = { sizeof(CURSORINFO) };
        if (GetCursorInfo(&ci)) {
            if (!(ci.flags & CURSOR_SHOWING)) {
                ShowCursor(TRUE);
            }
        }
        SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
    }
    return res;
}

void DrawCustomComboBox(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);

    SolidBrush bgBrush(Color(255, GetRValue(UG_CLR_CARD), GetGValue(UG_CLR_CARD), GetBValue(UG_CLR_CARD)));
    g.FillRectangle(&bgBrush, 0, 0, w, h);

    const int pillH = std::min(h, UgUi::RowH);
    GraphicsPath* path = CreateRoundRectPath(0.0f, 0.0f, (float)w, (float)pillH, 7.0f);
    SolidBrush editBrush(Color(255, GetRValue(CLR_EDIT_BG), GetGValue(CLR_EDIT_BG), GetBValue(CLR_EDIT_BG)));
    g.FillPath(&editBrush, path);
    delete path;

    int btnWidth = 26;
    bool isChevronHovered = (g_HoveredComboChevron == hWnd);

    int sel = static_cast<int>(SendMessageW(hWnd, CB_GETCURSEL, 0, 0));
    if (sel != CB_ERR) {
        wchar_t buf[256] = { 0 };
        SendMessageW(hWnd, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(buf));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT);
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_hFont));
        RECT textRc = { 10, 0, w - btnWidth - 4, pillH };
        DrawTextW(hdc, buf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
    }

    const wchar_t* chev = (g_ComboPresetOpen || UgIsDropdownOpen(hWnd)) ? L"\x25B2" : L"\x25BC";
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isChevronHovered ? g_ugTheme.textStrong : CLR_TEXT_MUTED);
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_hSmallFont));
    RECT arrowRc = { w - btnWidth, 0, w, pillH };
    DrawTextW(hdc, chev, -1, &arrowRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

LRESULT CALLBACK ComboSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        UgOpenCustomDropdown(hWnd);
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_SPACE || wParam == VK_DOWN || wParam == VK_F4) {
            UgOpenCustomDropdown(hWnd);
            return 0;
        }
        break;
    case WM_MOUSEMOVE: {
        RECT rc; GetClientRect(hWnd, &rc);
        int btnWidth = 26;
        int x = GET_X_LPARAM(lParam);
        bool inChevron = (x >= (rc.right - rc.left) - btnWidth);
        HWND target = inChevron ? hWnd : nullptr;

        if (g_HoveredComboChevron != target) {
            g_HoveredComboChevron = target;
            RECT arrowOnly{ rc.right - btnWidth, 0, rc.right, rc.bottom };   // repaint only the triangle
            InvalidateRect(hWnd, &arrowOnly, FALSE);
        }

        TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hWnd, 0 };
        TrackMouseEvent(&tme);
        // The native combo box would paint its own hot highlight over the preset name. Only forward the
        // move while the left button is held (list selection by dragging).
        if (!(wParam & MK_LBUTTON)) return 0;
        break;
    }
    case WM_MOUSELEAVE: {
        if (g_HoveredComboChevron == hWnd) {
            g_HoveredComboChevron = nullptr;
            RECT arrowOnly{}; GetClientRect(hWnd, &arrowOnly);
            arrowOnly.left = arrowOnly.right - 26;
            InvalidateRect(hWnd, &arrowOnly, FALSE);
        }
        return 0;
    }
    case WM_NCPAINT:
        return 0;
    case WM_PAINT: {
        UgPaintBuffered(hWnd, [hWnd](HDC memDC) { DrawCustomComboBox(hWnd, memDC); });
        return 0;
    }
    case WM_PRINTCLIENT: {
        DrawCustomComboBox(hWnd, reinterpret_cast<HDC>(wParam));
        return 0;
    }
    }

    LRESULT res = CallWindowProcW(g_OldComboProc, hWnd, msg, wParam, lParam);
    if (msg == WM_KILLFOCUS || msg == WM_SETFOCUS || msg == WM_ENABLE) {
        InvalidateRect(hWnd, nullptr, FALSE);
    }
    return res;
}

LRESULT CALLBACK ListSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WNDPROC oldProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    if (msg == WM_MOUSEWHEEL) {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int top = static_cast<int>(SendMessageW(hWnd, LB_GETTOPINDEX, 0, 0));
        int total = static_cast<int>(SendMessageW(hWnd, LB_GETCOUNT, 0, 0));

        int step = 2;
        int newTop = (delta > 0) ? (top - step) : (top + step);
        if (newTop < 0) newTop = 0;
        if (newTop >= total) newTop = (total > 0) ? (total - 1) : 0;

        SendMessageW(hWnd, LB_SETTOPINDEX, newTop, 0);
        return 0;
    }
    return CallWindowProcW(oldProc, hWnd, msg, wParam, lParam);
}

LRESULT CALLBACK ButtonSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        // Match Gear: owner-draw buttons paint their complete surface in
        // WM_DRAWITEM. Suppress the native button-face erase that flashes white.
        return 1;
    case WM_MOUSEMOVE: {
        if (g_HoveredBtn != hWnd) {
            HWND prev = g_HoveredBtn;
            g_HoveredBtn = hWnd;
            if (prev && IsWindow(prev)) InvalidateRect(prev, nullptr, FALSE);
            InvalidateRect(hWnd, nullptr, FALSE);

            TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
        }
        break;
    }
    case WM_MOUSELEAVE: {
        if (g_HoveredBtn == hWnd) {
            g_HoveredBtn = nullptr;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        break;
    }
    }
    return CallWindowProcW(g_OldButtonProc, hWnd, msg, wParam, lParam);
}

void DrawGdiplusButton(LPDRAWITEMSTRUCT lpdis) {
    HDC hdc = lpdis->hDC;
    RECT rc = lpdis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    bool isPressed = (lpdis->itemState & ODS_SELECTED) != 0;
    bool isHovered = (g_HoveredBtn == lpdis->hwndItem);

    bool isClose = (lpdis->hwndItem == g_btnClose || lpdis->CtlID == ID_EDITOR_CLOSE);
    bool isMinimize = (lpdis->hwndItem == g_btnMinimize);
    bool isIconOnly = isClose || isMinimize;

    {
        Graphics g(hdc);
        SolidBrush bgBrush(Color(255, GetRValue(UG_CLR_CARD), GetGValue(UG_CLR_CARD), GetBValue(UG_CLR_CARD)));
        g.FillRectangle(&bgBrush, 0, 0, w, h);
    }

    if (isIconOnly) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);

        // Give the close control a real visible button surface as well as its
        // native 28x28 hit target, matching the rounded Save-button treatment.
        UgDrawMatteButton(g, 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 7.0f, isHovered, isPressed, false, true);

        Color iconColor = isPressed ? g_ugTheme.icon[2] :
            (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);

        Pen iconPen(iconColor, 2.0f);
        iconPen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        iconPen.SetLineJoin(LineJoinRound);
        float cx = static_cast<float>(w) / 2.0f;
        float cy = static_cast<float>(h) / 2.0f;
        if (isMinimize) {
            g.DrawLine(&iconPen, cx - 4.5f, cy, cx + 4.5f, cy);
        } else {
            g.DrawLine(&iconPen, cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f);
            g.DrawLine(&iconPen, cx - 4.0f, cy + 4.0f, cx + 4.0f, cy - 4.0f);
        }
        return;
    }

    float radius = (h >= 28) ? 8.0f : ((h <= 18) ? 3.0f : 5.0f);
    {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);

        const bool isGhostIcon = (lpdis->hwndItem == g_btnNew || lpdis->hwndItem == g_btnDelete || lpdis->hwndItem == g_btnRename);
        UgDrawMatteButton(g, 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), radius, isHovered, isPressed, (lpdis->itemState & ODS_DISABLED) != 0, isGhostIcon);
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isHovered ? g_ugTheme.textStrong : CLR_BTN_TEXT);

    bool isPresetAction = (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset);
    bool drawCheckmark = (isPresetAction && lpdis->hwndItem == g_btnRename);
    bool drawCross     = (isPresetAction && lpdis->hwndItem == g_btnNew);

    if (drawCheckmark) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        Pen pen(col, 2.0f);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);

        float cx = static_cast<float>(w) / 2.0f;
        float cy = static_cast<float>(h) / 2.0f;
        g.DrawLine(&pen, cx - 5.0f, cy, cx - 1.5f, cy + 4.0f);
        g.DrawLine(&pen, cx - 1.5f, cy + 4.0f, cx + 5.5f, cy - 4.5f);
        return;
    } else if (drawCross) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        Pen pen(col, 2.0f);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);

        float cx = static_cast<float>(w) / 2.0f;
        float cy = static_cast<float>(h) / 2.0f;
        float sz = 4.5f;
        g.DrawLine(&pen, cx - sz, cy - sz, cx + sz, cy + sz);
        g.DrawLine(&pen, cx - sz, cy + sz, cx + sz, cy - sz);
        return;
    }

    const bool isTrashBtn  = (!isPresetAction && lpdis->hwndItem == g_btnDelete);
    const bool isPlusBtn   = (!isPresetAction && lpdis->hwndItem == g_btnNew);
    const bool isPencilBtn = (!isPresetAction && lpdis->hwndItem == g_btnRename);
    if (isTrashBtn || isPlusBtn || isPencilBtn) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        const bool isDis = (lpdis->itemState & ODS_DISABLED) != 0;
        Color icCol = isDis ? g_ugTheme.dimC :
            (isTrashBtn && isHovered ? UgColor(g_ugTheme.danger) :
            (isPressed ? g_ugTheme.icon[2] : (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0])));
        if (isTrashBtn)      UgDrawTrashIcon(g, static_cast<float>(w), static_cast<float>(h), icCol);
        else if (isPlusBtn)  UgDrawPlusIcon(g, static_cast<float>(w), static_cast<float>(h), icCol);
        else                 UgDrawPencilIcon(g, static_cast<float>(w), static_cast<float>(h), icCol);
        return;
    }

    wchar_t btnText[128] = { 0 };
    GetWindowTextW(lpdis->hwndItem, btnText, 128);
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_hFont));
    DrawTextW(hdc, btnText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
}

// -----------------------------------------------------------------------------
// Utility helpers
// -----------------------------------------------------------------------------
std::uint64_t QpcNowUs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<std::uint64_t>((static_cast<long double>(now.QuadPart) * 1000000.0L) /
                                      static_cast<long double>(freq.QuadPart));
}

bool WaitUntil(PlaybackSession& session, std::uint64_t deadlineUs) {
    for (;;) {
        if (session.stop.load(std::memory_order_acquire)) return false;
        const std::uint64_t now = QpcNowUs();
        if (now >= deadlineUs) return true;

        const std::uint64_t remaining = deadlineUs - now;
        if (remaining > 2000) {
            DWORD ms = static_cast<DWORD>((remaining - 1000) / 1000);
            if (ms > 0) {
                DWORD result = WaitForSingleObject(session.wakeEvent, ms);
                if (result == WAIT_OBJECT_0 || session.stop.load(std::memory_order_acquire)) return false;
            }
        } else if (remaining > 500) {
            Sleep(0);
        } else {
            _mm_pause();
        }
    }
}

std::wstring Trim(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::wstring Upper(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return towupper(c); });
    return s;
}

std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                                nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                                nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                        out.data(), n);
    return out;
}

std::vector<std::wstring> SplitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = text.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        lines.push_back(line);
        if (end == text.size()) break;
        start = end + 1;
    }
    return lines;
}

std::vector<std::wstring> SplitPipe(const std::wstring& s) {
    std::vector<std::wstring> parts;
    size_t start = 0;
    while (start <= s.size()) {
        size_t end = s.find(L'|', start);
        if (end == std::wstring::npos) end = s.size();
        parts.push_back(Trim(s.substr(start, end - start)));
        if (end == s.size()) break;
        start = end + 1;
    }
    return parts;
}

std::wstring FormatDouble(double v) {
    wchar_t buf[64]{};
    swprintf_s(buf, L"%.3f", v);
    return buf;
}

bool IsValidPresetName(const std::wstring& name) {
    if (name.empty() || name.size() > 64) return false;
    for (wchar_t c : name) {
        if (c == L'|' || c == L'\r' || c == L'\n' || c == L'\0') return false;
    }
    return true;
}

std::wstring NormalizeClassSortString(const std::wstring& s) {
    std::wstring upper; upper.reserve(s.size()); for(wchar_t c:s){if(c>=L'a'&&c<=L'z')c-=32;else if(c>=L'а'&&c<=L'я')c-=32;else if(c==L'ё')c=L'Ё';upper.push_back(c);}
    struct M { const wchar_t* token; wchar_t out; };
    static const M m[]={{L"КЬЮ",L'Q'},{L"КУ",L'Q'},{L"ЭН",L'N'},{L"ЭР",L'R'},{L"АШ",L'H'},{L"ЭС",L'S'},{L"ЕС",L'S'},
    {L"А",L'A'},{L"Б",L'B'},{L"В",L'B'},{L"С",L'C'},{L"Д",L'D'},{L"Е",L'E'},{L"Ё",L'E'},{L"Ф",L'F'},{L"Г",L'G'},{L"Х",L'H'},
    {L"И",L'I'},{L"Й",L'I'},{L"Ж",L'J'},{L"К",L'K'},{L"Л",L'L'},{L"М",L'M'},{L"Н",L'H'},{L"П",L'P'},{L"Р",L'P'},{L"Т",L'T'}};
    for(const auto& x:m){size_t n=wcslen(x.token);if(upper.size()>=n&&upper.compare(0,n,x.token)==0)return std::wstring(1,x.out)+s.substr(n);}
    return s;
}

bool CompareClassPresetsW(const std::wstring& a, const std::wstring& b) {
    std::wstring na = NormalizeClassSortString(a);
    std::wstring nb = NormalizeClassSortString(b);
    const int normalizedCmp = _wcsicmp(na.c_str(), nb.c_str());
    if (normalizedCmp != 0) return normalizedCmp < 0;
    const int ci = _wcsicmp(a.c_str(), b.c_str());
    if (ci != 0) return ci < 0;
    return a < b;
}

void SortPresets() {
    std::wstring activeName;
    if (!g_presets.empty() && g_activePreset < g_presets.size()) activeName = g_presets[g_activePreset].name;
    std::sort(g_presets.begin(), g_presets.end(), [](const Preset& a, const Preset& b) {
        return CompareClassPresetsW(a.name, b.name);
    });
    if (g_presets.empty()) {
        g_activePreset = 0;
        return;
    }
    for (size_t i = 0; i < g_presets.size(); ++i) {
        if (_wcsicmp(g_presets[i].name.c_str(), activeName.c_str()) == 0) {
            g_activePreset = i;
            return;
        }
    }
    g_activePreset = std::min(g_activePreset, g_presets.size() - 1);
}

const wchar_t* StepTypeName(StepType t) {
    switch (t) {
        case StepType::KeyDown: return L"KEY_DOWN";
        case StepType::KeyUp: return L"KEY_UP";
        case StepType::MouseDown: return L"MOUSE_DOWN";
        case StepType::MouseUp: return L"MOUSE_UP";
        case StepType::LoopStart: return L"LOOP_START";
        case StepType::LoopEnd: return L"LOOP_END";
    }
    return L"KEY_DOWN";
}

std::wstring MouseName(UINT code) {
    switch (code) {
        case 0: return L"LEFT";
        case 1: return L"RIGHT";
        case 2: return L"MIDDLE";
    }
    return L"LEFT";
}

UINT ParseMouseName(const std::wstring& value) {
    std::wstring v = Upper(Trim(value));
    if (v == L"LEFT" || v == L"LMB") return 0;
    if (v == L"RIGHT" || v == L"RMB") return 1;
    if (v == L"MIDDLE" || v == L"MMB") return 2;
    try { return static_cast<UINT>(std::stoul(v)); } catch (...) { return 0; }
}

std::wstring KeyName(UINT vk) {
    if (vk == VK_OEM_3) return L"`";
    if (vk == VK_OEM_MINUS) return L"-";
    if (vk == VK_OEM_PLUS) return L"=";
    if (vk == VK_OEM_4) return L"[";
    if (vk == VK_OEM_6) return L"]";
    if (vk == VK_OEM_5) return L"\\";
    if (vk == VK_OEM_1) return L";";
    if (vk == VK_OEM_7) return L"'";
    if (vk == VK_OEM_COMMA) return L",";
    if (vk == VK_OEM_PERIOD) return L".";
    if (vk == VK_OEM_2) return L"/";
    if (vk >= L'A' && vk <= L'Z') return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= L'0' && vk <= L'9') return std::wstring(1, static_cast<wchar_t>(vk));

    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    LONG lp = static_cast<LONG>(scan << 16);
    if (vk == VK_RCONTROL || vk == VK_RMENU || vk == VK_INSERT || vk == VK_DELETE ||
        vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT ||
        vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN ||
        vk == VK_DIVIDE || vk == VK_NUMLOCK) {
        lp |= (1L << 24);
    }
    wchar_t name[128]{};
    if (GetKeyNameTextW(lp, name, static_cast<int>(std::size(name))) > 0) return name;
    return L"VK_" + std::to_wstring(vk);
}

UINT ParseKeyToken(const std::wstring& token) {
    std::wstring v = Trim(token);
    std::wstring u = Upper(v);
    if (u.rfind(L"VK_", 0) == 0) {
        try { return static_cast<UINT>(std::stoul(u.substr(3))); } catch (...) {}
    }
    if (u.size() == 1 && u[0] >= L'A' && u[0] <= L'Z') return static_cast<UINT>(u[0]);
    if (u.size() == 1 && u[0] >= L'0' && u[0] <= L'9') return static_cast<UINT>(u[0]);

    static const std::pair<const wchar_t*, UINT> names[] = {
        {L"SPACE", VK_SPACE}, {L"TAB", VK_TAB}, {L"ENTER", VK_RETURN}, {L"RETURN", VK_RETURN},
        {L"ESC", VK_ESCAPE}, {L"ESCAPE", VK_ESCAPE}, {L"SHIFT", VK_SHIFT}, {L"CTRL", VK_CONTROL},
        {L"CONTROL", VK_CONTROL}, {L"ALT", VK_MENU}, {L"CAPSLOCK", VK_CAPITAL}, {L"BACKSPACE", VK_BACK},
        {L"BACK", VK_BACK}, {L"DELETE", VK_DELETE}, {L"DEL", VK_DELETE}, {L"INSERT", VK_INSERT},
        {L"HOME", VK_HOME}, {L"END", VK_END}, {L"PGUP", VK_PRIOR}, {L"PAGEUP", VK_PRIOR},
        {L"PGDN", VK_NEXT}, {L"PAGEDOWN", VK_NEXT}, {L"LEFT", VK_LEFT}, {L"RIGHT", VK_RIGHT},
        {L"UP", VK_UP}, {L"DOWN", VK_DOWN}, {L"NUMLOCK", VK_NUMLOCK}, {L"DIVIDE", VK_DIVIDE},
        {L"PRINTSCREEN", VK_SNAPSHOT}, {L"PAUSE", VK_PAUSE}, {L"APPS", VK_APPS},
        {L"LWIN", VK_LWIN}, {L"RWIN", VK_RWIN},
        {L"F1", VK_F1}, {L"F2", VK_F2}, {L"F3", VK_F3}, {L"F4", VK_F4}, {L"F5", VK_F5},
        {L"F6", VK_F6}, {L"F7", VK_F7}, {L"F8", VK_F8}, {L"F9", VK_F9}, {L"F10", VK_F10},
        {L"F11", VK_F11}, {L"F12", VK_F12}, {L"F13", VK_F13}, {L"F14", VK_F14}, {L"F15", VK_F15},
        {L"F16", VK_F16}, {L"F17", VK_F17}, {L"F18", VK_F18}, {L"F19", VK_F19}, {L"F20", VK_F20},
        {L"F21", VK_F21}, {L"F22", VK_F22}, {L"F23", VK_F23}, {L"F24", VK_F24}
    };
    for (const auto& p : names) if (u == p.first) return p.second;

    if (v.size() == 1) {
        SHORT code = VkKeyScanW(v[0]);
        if (code != -1) return static_cast<UINT>(LOBYTE(code));
    }

    try {
        unsigned long n = std::stoul(v);
        if (n <= 255) return static_cast<UINT>(n);
    } catch (...) {}
    return 0;
}

bool IsModifier(UINT vk) {
    return vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_CONTROL ||
           vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU ||
           vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_SHIFT ||
           vk == VK_LWIN || vk == VK_RWIN;
}

std::wstring FormatHotkey(UINT hk) {
    std::wstring s;
    if (hk & 0x0200) s += L"Ctrl + ";
    if (hk & 0x0400) s += L"Alt + ";
    if (hk & 0x0100) s += L"Shift + ";
    if (hk & 0x0800) s += L"Win + ";
    s += KeyName(hk & 0xFF);
    return s;
}

std::wstring StepToEditorLine(const Step& s) {
    std::wstring keyOrButton;
    std::wstring extra = L"-";
    if (s.type == StepType::KeyDown || s.type == StepType::KeyUp) {
        keyOrButton = KeyName(s.code);
    } else {
        keyOrButton = MouseName(s.code);
        extra = std::to_wstring(s.x) + L"," + std::to_wstring(s.y);
    }
    return std::wstring(StepTypeName(s.type)) + L" | " + keyOrButton + L" | " + FormatDouble(s.delayAfterMs) +
           L" | " + extra;
}

std::wstring StepsToEditorText(const std::vector<Step>& steps) {
    std::wstring text;
    int depth = 0;
    for (const Step& s : steps) {
        if (s.type == StepType::LoopEnd) depth = std::max(0, depth - 1);
        
        std::wstring indent(depth * 4, L' ');

        if (s.type == StepType::LoopStart) {
            text += indent + L"LOOP " + std::to_wstring(s.code) + L"\r\n";
            depth++;
        } else if (s.type == StepType::LoopEnd) {
            text += indent + L"END\r\n";
        } else {
            text += indent + StepToEditorLine(s) + L"\r\n";
        }
    }
    return text;
}

bool ParseEditorText(const std::wstring& text, std::vector<Step>& out, std::wstring& error) {
    out.clear();
    const auto lines = SplitLines(text);
    int loopDepth = 0;

    for (size_t lineNo = 0; lineNo < lines.size(); ++lineNo) {
        std::wstring line = Trim(lines[lineNo]);
        if (line.empty()) continue;

        std::wstring uline = Upper(line);
        if (uline.rfind(L"LOOP ", 0) == 0) {
            Step s{};
            s.type = StepType::LoopStart;
            try {
                s.code = std::stoul(line.substr(5));
                if (s.code == 0) throw std::invalid_argument("0");
            } catch (...) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": LOOP count must be a positive integer.";
                return false;
            }
            out.push_back(s);
            loopDepth++;
            continue;
        }
        if (uline == L"END") {
            if (loopDepth == 0) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": END without matching LOOP.";
                return false;
            }
            Step s{};
            s.type = StepType::LoopEnd;
            out.push_back(s);
            loopDepth--;
            continue;
        }

        auto fields = SplitPipe(line);
        if (fields.size() < 3 || fields.size() > 4) {
            error = L"Line " + std::to_wstring(lineNo + 1) + L": expected 4 fields separated by |.";
            return false;
        }

        Step s{};
        std::wstring action = Upper(fields[0]);
        if (action == L"KEY_DOWN") s.type = StepType::KeyDown;
        else if (action == L"KEY_UP") s.type = StepType::KeyUp;
        else if (action == L"MOUSE_DOWN") s.type = StepType::MouseDown;
        else if (action == L"MOUSE_UP") s.type = StepType::MouseUp;
        else {
            error = L"Line " + std::to_wstring(lineNo + 1) + L": unknown action.";
            return false;
        }

        if (s.type == StepType::KeyDown || s.type == StepType::KeyUp) {
            s.code = ParseKeyToken(fields[1]);
            if (s.code == 0) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": invalid key.";
                return false;
            }
        } else {
            s.code = ParseMouseName(fields[1]);
            if (s.code > 2) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": invalid mouse button.";
                return false;
            }
            if (fields.size() != 4) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": mouse step needs coordinates.";
                return false;
            }
            size_t comma = fields[3].find(L',');
            if (comma == std::wstring::npos) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": coordinates must be X,Y.";
                return false;
            }
            try {
                s.x = static_cast<LONG>(std::stol(Trim(fields[3].substr(0, comma))));
                s.y = static_cast<LONG>(std::stol(Trim(fields[3].substr(comma + 1))));
            } catch (...) {
                error = L"Line " + std::to_wstring(lineNo + 1) + L": invalid coordinates.";
                return false;
            }
        }

        try {
            s.delayAfterMs = std::stod(fields[2]);
        } catch (...) {
            error = L"Line " + std::to_wstring(lineNo + 1) + L": invalid delay.";
            return false;
        }
        if (!std::isfinite(s.delayAfterMs) || s.delayAfterMs < 0.0 || s.delayAfterMs > 3600000.0) {
            error = L"Line " + std::to_wstring(lineNo + 1) + L": delay must be 0..3600000 ms.";
            return false;
        }
        if (out.size() >= 20000) {
            error = L"The macro is too large (maximum 20,000 steps).";
            return false;
        }
        out.push_back(s);
    }

    if (loopDepth > 0) {
        error = L"Missing END for one or more LOOP blocks.";
        return false;
    }

    if (!out.empty() && out.back().type != StepType::LoopStart && out.back().type != StepType::LoopEnd) {
        out.back().delayAfterMs = 0.0;
    }
    return true;
}

void NormalizeStepTimestamps(std::vector<Step>& steps) {
    std::uint64_t t = 0;
    for (Step& s : steps) {
        s.timestampUs = t;
        const double safeMs = std::isfinite(s.delayAfterMs) && s.delayAfterMs > 0.0 ? s.delayAfterMs : 0.0;
        t += static_cast<std::uint64_t>(std::llround(safeMs * 1000.0));
    }
}

std::wstring StepToConfig(const Step& s) {
    if (s.type == StepType::LoopStart) {
        return L"LOOP_START|" + std::to_wstring(s.code) + L"|0.0|-|0";
    } else if (s.type == StepType::LoopEnd) {
        return L"LOOP_END|0|0.0|-|0";
    }
    std::wstring extra = L"-";
    if (s.type == StepType::MouseDown || s.type == StepType::MouseUp) {
        extra = std::to_wstring(s.x) + L"," + std::to_wstring(s.y);
    }
    return std::wstring(StepTypeName(s.type)) + L"|" + std::to_wstring(s.code) + L"|" + FormatDouble(s.delayAfterMs) +
           L"|" + extra + L"|" + std::to_wstring(s.timestampUs);
}

bool ParseConfigStep(const std::wstring& value, Step& s) {
    auto f = SplitPipe(value);
    if (f.size() != 5) return false;
    std::wstring action = Upper(f[0]);
    if (action == L"KEY_DOWN") s.type = StepType::KeyDown;
    else if (action == L"KEY_UP") s.type = StepType::KeyUp;
    else if (action == L"MOUSE_DOWN") s.type = StepType::MouseDown;
    else if (action == L"MOUSE_UP") s.type = StepType::MouseUp;
    else if (action == L"LOOP_START") s.type = StepType::LoopStart;
    else if (action == L"LOOP_END") s.type = StepType::LoopEnd;
    else return false;
    
    try {
        s.code = static_cast<UINT>(std::stoul(f[1]));
        s.delayAfterMs = std::stod(f[2]);
        s.timestampUs = std::stoull(f[4]);
        if (s.type == StepType::MouseDown || s.type == StepType::MouseUp) {
            size_t comma = f[3].find(L',');
            if (comma == std::wstring::npos) return false;
            s.x = static_cast<LONG>(std::stol(f[3].substr(0, comma)));
            s.y = static_cast<LONG>(std::stol(f[3].substr(comma + 1)));
        }
    } catch (...) {
        return false;
    }
    bool codeValid = (s.type == StepType::LoopStart || s.type == StepType::LoopEnd) || (s.code <= 255);
    return s.delayAfterMs >= 0.0 && s.delayAfterMs <= 3600000.0 && codeValid;
}

// -----------------------------------------------------------------------------
// Elevation
// -----------------------------------------------------------------------------
bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

bool EnsureElevated() {
    if (IsProcessElevated()) return true;

    wchar_t exe[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    if (!len || len >= std::size(exe)) return false;

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        return false;
    }
    if (sei.hProcess) CloseHandle(sei.hProcess);
    return false;
}

// -----------------------------------------------------------------------------
// DWM / window styling
// -----------------------------------------------------------------------------
void ApplyDwmRounding(HWND hwnd) {
    HMODULE hDwm = LoadLibraryA("dwmapi.dll");
    if (hDwm) {
        typedef HRESULT (WINAPI *pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
        pfnDwmSetWindowAttribute setAttr = reinterpret_cast<pfnDwmSetWindowAttribute>(GetProcAddress(hDwm, "DwmSetWindowAttribute"));
        if (setAttr) {
            DWORD preference = 2; // DWMWCP_ROUND
            setAttr(hwnd, 33, &preference, sizeof(preference));
        }
        FreeLibrary(hDwm);
    }
}

void ApplyCaptureExclusion(HWND hwnd) {
    ApplyCaptureAffinity(hwnd);
}

// -----------------------------------------------------------------------------
// Config persistence
// -----------------------------------------------------------------------------
std::filesystem::path GetConfigPath() {
    const std::filesystem::path configDir = GetSharedConfigDirW();
    if (configDir.empty()) return {};
    const std::filesystem::path configPath = configDir / L"WarmPreset.ini";
    const std::filesystem::path oldCombinedPath = configDir / L"MacroConfig.ini";
    std::error_code migrateEc;
    if (!std::filesystem::exists(configPath, migrateEc) && std::filesystem::exists(oldCombinedPath, migrateEc)) {
        migrateEc.clear();
        std::filesystem::copy_file(oldCombinedPath, configPath, std::filesystem::copy_options::none, migrateEc);
    }

    wchar_t exePath[32768]{};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
    if (len && len < std::size(exePath)) {
        const std::filesystem::path legacyPath = std::filesystem::path(exePath).parent_path() / L"macro_config.ini";
        std::error_code ec;
        if (!std::filesystem::exists(configPath, ec) && std::filesystem::exists(legacyPath, ec)) {
            ec.clear();
            std::filesystem::copy_file(legacyPath, configPath, std::filesystem::copy_options::none, ec);
            if (!ec) std::filesystem::remove(legacyPath, ec);
        }
    }
    return configPath;
}

std::vector<Step> DefaultSampleSteps() {
    std::vector<Step> steps;
    Step down{};
    down.type = StepType::KeyDown;
    down.code = static_cast<UINT>('A');
    down.delayAfterMs = 50.0;
    steps.push_back(down);

    Step up{};
    up.type = StepType::KeyUp;
    up.code = static_cast<UINT>('A');
    up.delayAfterMs = 0.0;
    steps.push_back(up);

    NormalizeStepTimestamps(steps);
    return steps;
}

bool CreateDefaultConfigFile() {
    if (g_configPath.empty() || !g_configPath.is_absolute()) return false;
    g_warmConfigWriteAllowed.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_presets.clear();
        g_presets.push_back(Preset{L"Default", DefaultSampleSteps()});
        g_activePreset = 0;
    }
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        g_playHotkey = VK_F9;
        g_recordHotkey = VK_F8;
        g_listenTarget.store(ListenTarget::None, std::memory_order_release);
        g_pendingHotkeyTarget.store(ListenTarget::None, std::memory_order_release);
        g_pendingHotkeyVk = 0;
        g_pendingHotkeyOldVk = 0;
    }
    for (const auto& kv : ReadGeneralIniSection("Warm")) {
        try {
            if (kv.first == "PlayHotkey") { UINT v = static_cast<UINT>(std::stoul(kv.second)); if (v) g_playHotkey = v; }
            else if (kv.first == "RecordHotkey") { UINT v = static_cast<UINT>(std::stoul(kv.second)); if (v) g_recordHotkey = v; }
        } catch (...) {}
    }
    SyncAtomicHotkeys();
    return SaveConfig();
}

bool EnsureConfigFileExists() {
    std::error_code ec;
    if (std::filesystem::exists(g_configPath, ec)) return true;
    return CreateDefaultConfigFile();
}

bool SaveConfig() {
    if (!g_warmConfigWriteAllowed.load(std::memory_order_acquire)) return false;
    std::vector<Preset> presets; size_t active=0; UINT playVk=VK_F9,recordVk=VK_F8;
    {std::lock_guard<std::mutex> lock(g_stateMutex);presets=g_presets;active=g_activePreset;}
    {std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);playVk=g_playHotkey;recordVk=g_recordHotkey;}
    std::wstring activeName=presets.empty()?L"Default":presets[std::min(active,presets.size()-1)].name;
    for(auto& p:presets)p.name=NormalizeClassSortString(p.name);
    std::sort(presets.begin(),presets.end(),[](const Preset&a,const Preset&b){return CompareClassPresetsW(a.name,b.name);});
    activeName=NormalizeClassSortString(activeName);
    {std::lock_guard<std::mutex> lock(g_stateMutex);g_presets=presets;g_activePreset=0;for(size_t i=0;i<g_presets.size();++i)if(g_presets[i].name==activeName){g_activePreset=i;break;}}
    const auto temp=g_configPath.parent_path()/(g_configPath.filename().wstring()+L".tmp");
    std::ofstream file(temp,std::ios::binary|std::ios::trunc);if(!file)return false;
    for(const Preset& p:presets){file<<"Name = "<<WideToUtf8(p.name)<<"\n";for(const Step& step:p.steps)file<<"Step="<<WideToUtf8(StepToConfig(step))<<"\n";file<<"\n";}
    file.flush();if(!file)return false;file.close();
    if(!MoveFileExW(temp.c_str(),g_configPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());return false;}
    return WriteGeneralIniSection("Warm",{{"LastWarmPreset",WideToUtf8(activeName)},{"PlayHotkey",std::to_string(playVk)},{"RecordHotkey",std::to_string(recordVk)}});
}

bool LoadConfig() {
    g_presets.clear(); g_playHotkey=VK_F9; g_recordHotkey=VK_F8; std::wstring desiredActive=L"Default";
    std::filesystem::path sourcePath=g_configPath; std::ifstream file(sourcePath,std::ios::binary);
    if(!file){sourcePath=g_configPath.parent_path()/L"MacroConfig.ini";file.open(sourcePath,std::ios::binary);}
    if(!file)return CreateDefaultConfigFile();
    std::string bytes((std::istreambuf_iterator<char>(file)),{});
    const bool warmSourceParsed = !bytes.empty();
    if(bytes.size()>=3&&(unsigned char)bytes[0]==0xEF&&(unsigned char)bytes[1]==0xBB&&(unsigned char)bytes[2]==0xBF)bytes.erase(0,3);
    std::wstring text=Utf8ToWide(bytes);Preset current{};bool have=false;bool legacySettings=false;
    bool warmParseHadError = false; size_t declaredWarmPresetCount = 0;
    auto finish=[&](){if(have){if(!IsValidPresetName(current.name))current.name=L"Default";current.name=NormalizeClassSortString(current.name);g_presets.push_back(std::move(current));current=Preset{};have=false;}};
    for(const auto& raw:SplitLines(text)){std::wstring line=Trim(raw);if(line.empty()||line[0]==L';'||line[0]==L'#')continue;
        if(line.front()==L'['&&line.back()==L']'){finish();legacySettings=(line==L"[Settings]");continue;}
        size_t eq=line.find(L'=');if(eq==std::wstring::npos){if(!legacySettings)warmParseHadError=true;continue;}std::wstring key=Trim(line.substr(0,eq)),val=Trim(line.substr(eq+1));
        if(key==L"Name"){finish();current=Preset{};current.name=val;have=true;++declaredWarmPresetCount;legacySettings=false;continue;}
        if(legacySettings){try{if(key==L"PlaybackVK"){UINT v=(UINT)std::stoul(val);if(v)g_playHotkey=v;}else if(key==L"RecordVK"){UINT v=(UINT)std::stoul(val);if(v)g_recordHotkey=v;}else if(key==L"ActivePreset")desiredActive=val;}catch(...){}continue;}
        if(have&&key==L"Step"){if(current.steps.size()<20000){Step step{};if(ParseConfigStep(val,step))current.steps.push_back(step);else warmParseHadError=true;}else warmParseHadError=true;}
    }
    finish();
    for(const auto& kv:ReadGeneralIniSection("Warm")){try{if(kv.first=="PlayHotkey" || kv.first=="PlaybackVK"){UINT v=(UINT)std::stoul(kv.second);if(v)g_playHotkey=v;}else if(kv.first=="RecordHotkey" || kv.first=="RecordVK"){UINT v=(UINT)std::stoul(kv.second);if(v)g_recordHotkey=v;}else if(kv.first=="LastWarmPreset" || kv.first=="ActivePreset")desiredActive=Utf8ToWide(kv.second);}catch(...){}}
    const bool warmPresetDataValid = warmSourceParsed && !warmParseHadError && !g_presets.empty() && declaredWarmPresetCount == g_presets.size();
    g_warmConfigWriteAllowed.store(warmPresetDataValid, std::memory_order_release);
    if(g_presets.empty())g_presets.push_back(Preset{L"Default",DefaultSampleSteps()});
    std::sort(g_presets.begin(),g_presets.end(),[](const Preset&a,const Preset&b){return CompareClassPresetsW(a.name,b.name);});
    g_activePreset=0;for(size_t i=0;i<g_presets.size();++i)if(g_presets[i].name==NormalizeClassSortString(desiredActive)){g_activePreset=i;break;}
    SyncAtomicHotkeys();
    if (warmPresetDataValid) SaveConfig();
    return true;
}

std::wstring CurrentStatus() {
    if (g_recording.load(std::memory_order_acquire)) return L"RECORDING";
    if (g_playbackRunning.load(std::memory_order_acquire)) return L"RUNNING";
    return L"IDLE";
}

void UpdateStatusLabel() {
    if (!g_lblStatus) return;
    if (SetTextIfChanged(g_lblStatus, CurrentStatus())) {
        InvalidateRect(g_lblStatus, nullptr, FALSE);
    }
}

// -----------------------------------------------------------------------------
// Playback input helpers
// -----------------------------------------------------------------------------
bool IsExtendedVk(UINT vk) {
    switch (vk) {
        case VK_RMENU: case VK_RCONTROL: case VK_INSERT: case VK_DELETE:
        case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        case VK_DIVIDE: case VK_NUMLOCK: case VK_SNAPSHOT:
            return true;
        default:
            return false;
    }
}

bool SendKeyboardEvent(UINT vk, bool keyUp) {
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (!scan || vk == VK_PACKET) return false;

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = static_cast<WORD>(vk);
    input.ki.wScan = static_cast<WORD>(scan);
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (keyUp ? KEYEVENTF_KEYUP : 0);
    if (IsExtendedVk(vk)) input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    input.ki.dwExtraInfo = kAppInputTag;
    return SendInput(1, &input, sizeof(INPUT)) == 1;
}

bool SendMouseButton(UINT button, bool down, LONG x, LONG y) {
    POINT screenPt{ x, y };
    HWND targetHwnd = WindowFromPoint(screenPt);
    
    if (targetHwnd) {
        HWND child = ChildWindowFromPointEx(targetHwnd, screenPt, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED);
        if (child && child != targetHwnd) {
            targetHwnd = child;
        }
    }
    
    POINT clientPt = screenPt;
    if (targetHwnd) {
        ScreenToClient(targetHwnd, &clientPt);
    }
    LPARAM lParam = MAKELPARAM(clientPt.x, clientPt.y);

    UINT msg = 0;
    WPARAM wParam = 0;
    
    switch (button) {
        case 0:
            msg = down ? WM_LBUTTONDOWN : WM_LBUTTONUP;
            wParam = down ? MK_LBUTTON : 0;
            break;
        case 1:
            msg = down ? WM_RBUTTONDOWN : WM_RBUTTONUP;
            wParam = down ? MK_RBUTTON : 0;
            break;
        case 2:
            msg = down ? WM_MBUTTONDOWN : WM_MBUTTONUP;
            wParam = down ? MK_MBUTTON : 0;
            break;
        default: return false;
    }

    if (targetHwnd) {
        PostMessageW(targetHwnd, WM_MOUSEMOVE, wParam, lParam);
        return PostMessageW(targetHwnd, msg, wParam, lParam) != 0;
    }
    
    return false;
}

void ReleaseAllHeld(PlaybackSession& session) {
    std::lock_guard<std::mutex> lock(session.inputMutex);
    for (UINT vk = 1; vk < 256; ++vk) {
        if (session.heldKeys[vk]) {
            SendKeyboardEvent(vk, true);
            session.heldKeys[vk] = false;
        }
    }
    for (UINT b = 0; b < 3; ++b) {
        if (session.heldMouse[b]) {
            POINT pt{};
            GetCursorPos(&pt);
            SendMouseButton(b, false, pt.x, pt.y);
            session.heldMouse[b] = false;
        }
    }
}

void PlaybackWorker(std::shared_ptr<PlaybackSession> session) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    std::uint64_t deadline = QpcNowUs();

    struct LoopState {
        size_t startIdx;
        UINT remaining;
    };
    std::vector<LoopState> stack;

    for (size_t i = 0; i < session->steps.size(); ++i) {
        if (session->stop.load(std::memory_order_acquire)) break;

        const Step& step = session->steps[i];

        if (step.type == StepType::LoopStart) {
            stack.push_back({i, step.code});
            continue;
        } else if (step.type == StepType::LoopEnd) {
            if (!stack.empty()) {
                if (stack.back().remaining > 1) {
                    stack.back().remaining--;
                    i = stack.back().startIdx;
                } else {
                    stack.pop_back();
                }
            }
            continue;
        }

        bool sent = false;
        {
            std::lock_guard<std::mutex> lock(session->inputMutex);
            if (step.type == StepType::KeyDown) {
                sent = SendKeyboardEvent(step.code, false);
                if (sent && step.code < session->heldKeys.size()) session->heldKeys[step.code] = true;
            } else if (step.type == StepType::KeyUp) {
                sent = SendKeyboardEvent(step.code, true);
                if (step.code < session->heldKeys.size()) session->heldKeys[step.code] = false;
            } else if (step.type == StepType::MouseDown) {
                sent = SendMouseButton(step.code, true, step.x, step.y);
                if (sent && step.code < session->heldMouse.size()) session->heldMouse[step.code] = true;
            } else if (step.type == StepType::MouseUp) {
                sent = SendMouseButton(step.code, false, step.x, step.y);
                if (step.code < session->heldMouse.size()) session->heldMouse[step.code] = false;
            }
        }
        (void)sent;

        std::uint64_t delayUs = static_cast<std::uint64_t>(std::llround(step.delayAfterMs * 1000.0));
        deadline += delayUs;
        if (delayUs && !WaitUntil(*session, deadline)) break;
    }

    ReleaseAllHeld(*session);
    if (session->wakeEvent) CloseHandle(session->wakeEvent);

    {
        std::lock_guard<std::mutex> lock(g_playMutex);
        if (g_playSession == session) {
            g_playSession.reset();
            g_playbackRunning.store(false, std::memory_order_release);
        }
    }
    if (g_main) PostMessageW(g_main, WM_APP_PLAYBACK_FINISHED, 0, 0);
}

void StartPlayback() {
    // Recording and playback are mutually exclusive. Ignore the request while recording.
    if (g_recording.load(std::memory_order_acquire)) return;
    if (g_playbackRunning.load(std::memory_order_acquire)) return;

    std::vector<Step> steps;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (g_presets.empty() || g_activePreset >= g_presets.size()) return;
        steps = g_presets[g_activePreset].steps;
    }
    if (steps.empty()) return;

    auto session = std::make_shared<PlaybackSession>();
    session->steps = std::move(steps);
    session->wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!session->wakeEvent) return;

    {
        std::lock_guard<std::mutex> lock(g_playMutex);
        g_playSession = session;
        g_playbackRunning.store(true, std::memory_order_release);
    }
    UpdateStatusLabel();
    std::thread(PlaybackWorker, session).detach();
}

void StopPlayback() {
    std::shared_ptr<PlaybackSession> session;
    {
        std::lock_guard<std::mutex> lock(g_playMutex);
        session = g_playSession;
    }
    if (!session) return;
    session->stop.store(true, std::memory_order_release);
    SetEvent(session->wakeEvent);
    UpdateStatusLabel();
}

// -----------------------------------------------------------------------------
// Recording hooks
// -----------------------------------------------------------------------------
void AppendRecordedStepLocked(const Step& s) {
    Step step = s;
    if (!g_recordedSteps.empty()) {
        const auto delta = step.timestampUs - g_recordedSteps.back().timestampUs;
        g_recordedSteps.back().delayAfterMs = static_cast<double>(delta) / 1000.0;
    }
    if (g_recordedSteps.size() < 20000) g_recordedSteps.push_back(step);
}

void ProcessRawInputEvent(const RawInputEvent& ev) {
    std::lock_guard<std::mutex> lock(g_recordMutex);
    if (ev.isMouse) {
        int button = -1;
        bool down = false;
        switch (ev.message) {
            case WM_LBUTTONDOWN: button = 0; down = true; break;
            case WM_LBUTTONUP: button = 0; down = false; break;
            case WM_RBUTTONDOWN: button = 1; down = true; break;
            case WM_RBUTTONUP: button = 1; down = false; break;
            case WM_MBUTTONDOWN: button = 2; down = true; break;
            case WM_MBUTTONUP: button = 2; down = false; break;
        }
        if (button != -1) {
            if (down && !g_recordMouse[button]) {
                Step s{};
                s.type = StepType::MouseDown;
                s.code = static_cast<UINT>(button);
                s.x = ev.x; s.y = ev.y;
                s.timestampUs = ev.timestampUs;
                AppendRecordedStepLocked(s);
                g_recordMouse[button] = true;
            } else if (!down && g_recordMouse[button]) {
                Step s{};
                s.type = StepType::MouseUp;
                s.code = static_cast<UINT>(button);
                s.x = ev.x; s.y = ev.y;
                s.timestampUs = ev.timestampUs;
                AppendRecordedStepLocked(s);
                g_recordMouse[button] = false;
            }
        }
    } else {
        const UINT vk = ev.vkCode;
        const bool keyUp = (ev.flags & LLKHF_UP) != 0;
        if (keyUp) {
            if (g_recordKeys[vk]) {
                Step s{};
                s.type = StepType::KeyUp;
                s.code = vk;
                s.timestampUs = ev.timestampUs;
                AppendRecordedStepLocked(s);
                g_recordKeys[vk] = false;
            }
        } else {
            if (!g_recordKeys[vk]) {
                Step s{};
                s.type = StepType::KeyDown;
                s.code = vk;
                s.timestampUs = ev.timestampUs;
                AppendRecordedStepLocked(s);
                g_recordKeys[vk] = true;
            }
        }
    }
}

void RecordingWorkerProc() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    RawInputEvent ev;
    while (g_recordWorkerRunning.load(std::memory_order_acquire)) {
        if (g_eventBuffer.pop(ev)) {
            ProcessRawInputEvent(ev);
        } else {
            Sleep(1);
        }
    }
    while (g_eventBuffer.pop(ev)) {
        ProcessRawInputEvent(ev);
    }
}

void CaptureHotkeyKeyDown(UINT newVk, ListenTarget target);
void FinishHotkeyListenOnKeyUp(UINT vk, ListenTarget target);
void CancelHotkeyListen();

LRESULT CALLBACK KeyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode < 0 || !lParam) return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
    const auto* kbd = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
    
    if ((kbd->flags & LLKHF_INJECTED) && (kbd->dwExtraInfo == kAppInputTag || kbd->dwExtraInfo == kGearInputTag)) {
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
    }

    const UINT vk = kbd->vkCode;
    const bool keyUp = (kbd->flags & LLKHF_UP) != 0;

    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    bool win = (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 || (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;

    ListenTarget listenTarget = g_listenTarget.load(std::memory_order_acquire);
    ListenTarget pendingTarget = g_pendingHotkeyTarget.load(std::memory_order_acquire);

    if (listenTarget != ListenTarget::None && !keyUp) {
        if (vk == VK_ESCAPE) {
            CancelHotkeyListen();
            return 1;
        }
        // Modifier keys are accepted on their own key-up; ordinary keys can
        // still be combined with Ctrl/Alt/Shift/Win.
        if (!IsModifier(vk)) {
            UINT newHk = vk;
            if (shift) newHk |= 0x0100;
            if (ctrl) newHk |= 0x0200;
            if (alt) newHk |= 0x0400;
            if (win) newHk |= 0x0800;
            CaptureHotkeyKeyDown(newHk, listenTarget);
            return 1;
        }
    }

    if (listenTarget != ListenTarget::None && keyUp && IsModifier(vk)) {
        CaptureHotkeyKeyDown(vk, listenTarget);
        FinishHotkeyListenOnKeyUp(vk, listenTarget);
        return 1;
    }

    if (pendingTarget != ListenTarget::None && keyUp &&
        (g_pendingHotkeyVk & 0xFF) == vk) {
        FinishHotkeyListenOnKeyUp(vk, pendingTarget);
        return 1;
    }

    auto CheckHotkey = [&](UINT hk) {
        if ((hk & 0xFF) != vk) return false;
        const bool baseIsShift = vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT;
        const bool baseIsCtrl = vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL;
        const bool baseIsAlt = vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU;
        const bool baseIsWin = vk == VK_LWIN || vk == VK_RWIN;
        if (bool(hk & 0x0100) != (shift && !baseIsShift)) return false;
        if (bool(hk & 0x0200) != (ctrl && !baseIsCtrl)) return false;
        if (bool(hk & 0x0400) != (alt && !baseIsAlt)) return false;
        if (bool(hk & 0x0800) != (win && !baseIsWin)) return false;
        return true;
    };

    bool isPlay = CheckHotkey(g_atomicPlayVk.load(std::memory_order_relaxed));
    bool isRec = CheckHotkey(g_atomicRecVk.load(std::memory_order_relaxed));

    static UINT lastSwallowedVk = 0;

    if (isPlay || isRec) {
        if (!keyUp) {
            if (lastSwallowedVk != vk) {
                lastSwallowedVk = vk;
                if (isPlay) PostMessageW(g_main, WM_APP_HOTKEY, HOTKEY_PLAY_ID, 0);
                else if (isRec) PostMessageW(g_main, WM_APP_HOTKEY, HOTKEY_RECORD_ID, 0);
            }
        } else {
            if (vk == lastSwallowedVk) lastSwallowedVk = 0;
        }
        return 1;
    } else if (keyUp && vk == lastSwallowedVk) {
        lastSwallowedVk = 0;
        return 1;
    }

    if (!g_recording.load(std::memory_order_acquire)) {
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
    }
    
    if (vk < 1 || vk > 255) return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
    
    RawInputEvent ev{};
    ev.isMouse = false;
    ev.message = static_cast<UINT>(wParam);
    ev.vkCode = vk;
    ev.flags = kbd->flags;
    ev.timestampUs = QpcNowUs() - g_recordStartUs;
    g_eventBuffer.push(ev);

    return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
}

LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode < 0 || !lParam) return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
    const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
    
    if ((ms->flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) && ms->dwExtraInfo == kAppInputTag) {
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
    }
    
    if (!g_recording.load(std::memory_order_acquire)) return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

    RawInputEvent ev{};
    ev.isMouse = true;
    ev.message = static_cast<UINT>(wParam);
    ev.x = ms->pt.x;
    ev.y = ms->pt.y;
    ev.timestampUs = QpcNowUs() - g_recordStartUs;
    g_eventBuffer.push(ev);

    return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
}

bool InstallRecordingHooks() {
    if (!g_keyboardHook) g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHookProc, g_hInst, 0);
    if (!g_mouseHook) g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, g_hInst, 0);
    if (!g_keyboardHook || !g_mouseHook) {
        if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
        return false;
    }
    return true;
}

void UninstallRecordingHooks() {
    if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
    g_mouseHook = nullptr;
}

void BeginRecording() {
    // Do not interrupt playback to start recording; ignore F8/button requests
    // until playback has fully completed or has been stopped by its own hotkey.
    if (g_recording.load(std::memory_order_acquire)) return;
    if (g_playbackRunning.load(std::memory_order_acquire)) return;
    CancelPresetAction();

    {
        std::lock_guard<std::mutex> lock(g_recordMutex);
        g_recordedSteps.clear();
        g_recordKeys.fill(false);
        g_recordMouse.fill(false);
        g_recordStartUs = QpcNowUs();
    }
    
    g_eventBuffer.reset();
    g_recordWorkerRunning.store(true, std::memory_order_release);
    g_recordWorkerThread = std::thread(RecordingWorkerProc);

    if (!InstallRecordingHooks()) {
        g_recordWorkerRunning.store(false, std::memory_order_release);
        if (g_recordWorkerThread.joinable()) g_recordWorkerThread.join();
        MessageBoxW(g_main, L"Unable to install the low-level keyboard/mouse hooks.", L"Macro Studio", MB_ICONERROR);
        return;
    }
    g_recording.store(true, std::memory_order_release);
    UpdateStatusLabel();
    InvalidateRect(g_main, nullptr, FALSE);
}

void StopRecording(bool saveToActivePreset) {
    if (!g_recording.load(std::memory_order_acquire)) return;
    g_recording.store(false, std::memory_order_release);
    UpdateStatusLabel();
    UninstallRecordingHooks();

    g_recordWorkerRunning.store(false, std::memory_order_release);
    if (g_recordWorkerThread.joinable()) {
        g_recordWorkerThread.join();
    }

    std::vector<Step> captured;
    {
        std::lock_guard<std::mutex> lock(g_recordMutex);
        captured = g_recordedSteps;
        if (!captured.empty()) captured.back().delayAfterMs = 0.0;
        g_recordKeys.fill(false);
        g_recordMouse.fill(false);
    }

    if (saveToActivePreset && !captured.empty()) {
        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            if (!g_presets.empty() && g_activePreset < g_presets.size()) {
                g_presets[g_activePreset].steps = std::move(captured);
            }
        }
        SaveConfig();
    }
    InvalidateRect(g_main, nullptr, FALSE);
}

// -----------------------------------------------------------------------------
// Hotkey rebinding
// -----------------------------------------------------------------------------
void SetButtonText(HWND hwnd, const std::wstring& text) {
    if (hwnd) SetTextIfChanged(hwnd, text);
}

void BeginHotkeyListen(ListenTarget target) {
    if (target == ListenTarget::None || g_recording.load(std::memory_order_acquire)) return;
    CancelPresetAction();

    std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
    if (g_listenTarget.load(std::memory_order_acquire) != ListenTarget::None || 
        g_pendingHotkeyTarget.load(std::memory_order_acquire) != ListenTarget::None) return;
    
    g_listenTarget.store(target, std::memory_order_release);
    g_pendingHotkeyTarget.store(ListenTarget::None, std::memory_order_release);
    g_pendingHotkeyVk = 0;
    g_pendingHotkeyOldVk = 0;

    RefreshMainText();
    InvalidateRect(g_main, nullptr, FALSE);
}

void CaptureHotkeyKeyDown(UINT newHk, ListenTarget target) {
    if (newHk == 0 || target == ListenTarget::None) return;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        if (g_listenTarget.load(std::memory_order_acquire) != target) return;
        
        g_pendingHotkeyTarget.store(target, std::memory_order_release);
        g_pendingHotkeyVk = newHk;
        g_pendingHotkeyOldVk = target == ListenTarget::Record ? g_recordHotkey : g_playHotkey;
        
        g_listenTarget.store(ListenTarget::None, std::memory_order_release);
    }
    RefreshMainText();
}

void FinishHotkeyListenOnKeyUp(UINT baseVk, ListenTarget target) {
    if (baseVk == 0 || target == ListenTarget::None) return;
    
    UINT oldHk = 0;
    UINT newHk = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        if (g_pendingHotkeyTarget.load(std::memory_order_acquire) != target) return;
        if ((g_pendingHotkeyVk & 0xFF) != baseVk) return;
        
        oldHk = g_pendingHotkeyOldVk;
        newHk = g_pendingHotkeyVk;
        
        g_pendingHotkeyTarget.store(ListenTarget::None, std::memory_order_release);
        g_pendingHotkeyVk = 0;
        g_pendingHotkeyOldVk = 0;
    }
    
    bool conflict = false;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        if (target == ListenTarget::Record) conflict = (newHk == g_playHotkey);
        else conflict = (newHk == g_recordHotkey);
    }
    
    if (conflict) {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        if (target == ListenTarget::Record) g_recordHotkey = oldHk;
        else g_playHotkey = oldHk;
    } else {
        {
            std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
            if (target == ListenTarget::Record) g_recordHotkey = newHk;
            else g_playHotkey = newHk;
        }
        SaveConfig();
    }
    SyncAtomicHotkeys();
    RefreshMainText();
}

void CancelHotkeyListen() {
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        g_listenTarget.store(ListenTarget::None, std::memory_order_release);
        g_pendingHotkeyTarget.store(ListenTarget::None, std::memory_order_release);
        g_pendingHotkeyVk = 0;
        g_pendingHotkeyOldVk = 0;
    }
    SyncAtomicHotkeys();
    RefreshMainText();
}

// -----------------------------------------------------------------------------
// UI / window creation helpers
// -----------------------------------------------------------------------------
void CancelPresetAction() {
    if (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset) {
        g_CreatingPreset = false;
        g_RenamingPreset = false;
        g_DeletingPreset = false;
        LayoutMainControls();
        RefreshMainText();
        SetFocus(g_main);
        InvalidateRect(g_main, nullptr, FALSE);
    }
}

void LayoutMainControls() {
    if (!g_main) return;
    ScopedLayoutPaint paintScope(g_main);
    
    bool isActionActive = (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset);

    // Preset selection row at y = 55
    if (isActionActive) {
        SetWindowBoundsIfChanged(g_lblDelPreset, 33, 89, 142, 32);

        SetWindowBoundsIfChanged(g_btnRename, 183, 89, 48, 32);
        SetWindowBoundsIfChanged(g_btnNew,    239, 89, 48, 32);

        if (g_DeletingPreset) {
            SetControlVisible(g_picker, false);
            SetControlVisible(g_edtNewPreset, false);
            SetControlVisible(g_lblDelPreset, true);
        } else {
            SetControlVisible(g_picker, false);
            SetControlVisible(g_lblDelPreset, false);
            SetControlVisible(g_edtNewPreset, true);
        }

        SetButtonText(g_btnRename, L"\x2713");
        SetButtonText(g_btnNew, L"\x2715");
        SetControlVisible(g_btnRename, true);
        SetControlVisible(g_btnNew, true);
        SetControlVisible(g_btnDelete, false);
    } else {
        SetWindowBoundsIfChanged(g_lblDelPreset, 33, 89, 142, 32);

        SetWindowBoundsIfChanged(g_btnNew,    183, 89, 32, 32);
        SetWindowBoundsIfChanged(g_btnDelete, 219, 89, 32, 32);
        SetWindowBoundsIfChanged(g_btnRename, 255, 89, 32, 32);

        SetControlVisible(g_picker, true);
        SetControlVisible(g_edtNewPreset, false);
        SetControlVisible(g_lblDelPreset, false);

        SetButtonText(g_btnNew, L"+");
        SetButtonText(g_btnDelete, L"-");
        SetButtonText(g_btnRename, L"\x270E");

        SetControlVisible(g_btnNew, true);
        SetControlVisible(g_btnDelete, true);
        SetControlVisible(g_btnRename, true);
    }

    // The remaining WARM controls keep their fixed positions. Moving them again
    // during preset actions caused unnecessary child-window redraws (Edit Steps flicker).
}

void InvalidateWarmPresetArea(HWND hwnd) {
    RECT rc{ 16, 80, 304, 130 };
    RedrawWindow(hwnd, &rc, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}

void RefreshMainText() {
    if (!g_picker) return;

    std::vector<std::wstring> presetNames;
    size_t sel = 0;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        presetNames.reserve(g_presets.size());
        for (const auto& p : g_presets) presetNames.push_back(p.name);
        if (!g_presets.empty() && g_activePreset < g_presets.size()) sel = g_activePreset;
    }
    SyncComboItems(g_picker, presetNames, static_cast<int>(sel));

    UINT playVk = VK_F9, recordVk = VK_F8;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hotkeyMutex);
        playVk = g_playHotkey;
        recordVk = g_recordHotkey;
    }

    if (g_lblRecord) SetTextIfChanged(g_lblRecord, L"Record [" + FormatHotkey(recordVk) + L"]");
    if (g_lblPlay) SetTextIfChanged(g_lblPlay, L"Play [" + FormatHotkey(playVk) + L"]");
    if (g_lblHint) SetTextIfChanged(g_lblHint, L"Record " + FormatHotkey(recordVk) + L"  \x00B7  Play " + FormatHotkey(playVk));

    auto isListening = [](ListenTarget t) {
        return g_listenTarget.load(std::memory_order_acquire) == t ||
               g_pendingHotkeyTarget.load(std::memory_order_acquire) == t;
    };

    if (g_btnRecord) SetButtonText(g_btnRecord, isListening(ListenTarget::Record) ? L"..." : L"Bind");
    if (g_btnHotkeyPlay) SetButtonText(g_btnHotkeyPlay, isListening(ListenTarget::Playback) ? L"..." : L"Bind");
    
    UpdateStatusLabel();
    if (g_hostWindow && g_moduleWindows[1]) PostMessageW(g_moduleWindows[1], HOST_WM_REFRESH_SETTINGS, 0, 0);
}

// -----------------------------------------------------------------------------
// Editor dialog
// -----------------------------------------------------------------------------
void CenterChild(HWND hwnd, HWND parent, int width, int height) {
    RECT pr{}; GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - width) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - height) / 2;
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
}

LRESULT CALLBACK EditorWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<EditorState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            state = reinterpret_cast<EditorState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
            state->hwnd = hwnd;
            return TRUE;
        }
        case WM_NCCALCSIZE: {
            if (wp == TRUE) return 0;
            break;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_CREATE: {
            state = reinterpret_cast<EditorState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            ApplyCaptureExclusion(hwnd);
            ApplyDwmRounding(hwnd);

            state->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            state->boldFont = CreateFontW(15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

            state->btnClose = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                            444, 16, 26, 26, hwnd,
                                            reinterpret_cast<HMENU>(ID_EDITOR_CLOSE), g_hInst, nullptr);

            std::wstring text;
            {
                std::lock_guard<std::mutex> lock(g_stateMutex);
                if (state->presetIndex < g_presets.size()) text = StepsToEditorText(g_presets[state->presetIndex].steps);
            }
            state->edit = CreateWindowExW(0, L"EDIT", text.c_str(),
                                          WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL |
                                          ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP,
                                          16, 52, 452, 256, hwnd, nullptr, g_hInst, nullptr);
            SetWindowTheme(state->edit, L"DarkMode_Explorer", nullptr);
                                          
            if (!g_OldEditProc) g_OldEditProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(state->edit, GWLP_WNDPROC));
            SetWindowLongPtrW(state->edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc));
            SendMessageW(state->edit, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), FALSE);

            state->btnSave = CreateWindowW(L"BUTTON", L"Save", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                           388, 318, 80, 26, hwnd,
                                           reinterpret_cast<HMENU>(ID_EDITOR_SAVE), g_hInst, nullptr);

            EnumChildWindows(hwnd, [](HWND child, LPARAM param) -> BOOL {
                char cls[32] = { 0 };
                GetClassNameA(child, cls, sizeof(cls));
                if (_stricmp(cls, "BUTTON") == 0) {
                    SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ButtonSubclassProc));
                }
                return TRUE;
            }, 0);

            SendMessageW(state->edit, EM_SETSEL, 0, 0);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt; GetCursorPos(&pt);
            RECT rcClose; GetWindowRect(state->btnClose, &rcClose);
            if (PtInRect(&rcClose, pt)) break;

            POINT clientPt = pt;
            ScreenToClient(hwnd, &clientPt);
            if (clientPt.y < 50) {
                ReleaseCapture();
                SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION,
                    MAKELPARAM(pt.x, pt.y));
                return 0;
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);

            Graphics g(hdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(CLR_BG), GetGValue(CLR_BG), GetBValue(CLR_BG)));
            g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);

            std::wstring presetName;
            {
                std::lock_guard<std::mutex> lock(g_stateMutex);
                if (state && state->presetIndex < g_presets.size()) presetName = g_presets[state->presetIndex].name;
            }
            std::wstring title = presetName;
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, CLR_TEXT);
            HFONT oldF = static_cast<HFONT>(SelectObject(hdc, state->boldFont));
            RECT textRc = { 20, 16, rc.right - 60, 46 };
            DrawTextW(hdc, title.c_str(), -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, oldF);

            SolidBrush editBoxBrush(Color(255, GetRValue(CLR_EDIT_BG), GetGValue(CLR_EDIT_BG), GetBValue(CLR_EDIT_BG)));
            GraphicsPath* bp = CreateRoundRectPath(14.0f, 50.0f, static_cast<float>(rc.right - 28), static_cast<float>(rc.bottom - 98), 8.0f);
            g.FillPath(&editBoxBrush, bp);
            delete bp;

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetBkColor(hdc, CLR_EDIT_BG);
            SetTextColor(hdc, CLR_TEXT);
            return reinterpret_cast<LRESULT>(g_hEditBgBrush);
        }
        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT lpdis = reinterpret_cast<LPDRAWITEMSTRUCT>(lp);
            if (lpdis->CtlType == ODT_BUTTON) {
                DrawGdiplusButton(lpdis);
                return TRUE;
            }
            break;
        }
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
            return TRUE;
        case WM_CLOSE: {
            if (state) {
                state->accepted = false;
                state->finished = true;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_COMMAND: {
            UINT id = LOWORD(wp);
            if (id == ID_EDITOR_CLOSE) {
                SendMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            if (id == ID_EDITOR_SAVE) {
                int len = GetWindowTextLengthW(state->edit);
                std::wstring text(static_cast<size_t>(len) + 1, L'\0');
                if (len > 0) {
                    GetWindowTextW(state->edit, text.data(), len + 1);
                    text.resize(static_cast<size_t>(len));
                } else {
                    text.clear();
                }
                std::wstring error;
                if (!ParseEditorText(text, state->result, error)) {
                    MessageBoxW(hwnd, error.c_str(), L"Invalid macro steps", MB_ICONERROR);
                    return 0;
                }
                NormalizeStepTimestamps(state->result);
                state->accepted = true;
                state->finished = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                state->accepted = false;
                state->finished = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_NCDESTROY:
            if (state) {
                state->finished = true;
                if (state->font) { DeleteObject(state->font); state->font = nullptr; }
                if (state->boldFont) { DeleteObject(state->boldFont); state->boldFont = nullptr; }
            }
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void SetWarmEditorHostHeight(int contentHeight) {
    if (g_main && IsWindow(g_main)) {
        RECT wr{};
        GetWindowRect(g_main, &wr);
        const int oldHeight = wr.bottom - wr.top;
        SetWindowPos(g_main, nullptr, 0, 0, MAIN_W, contentHeight,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        if (oldHeight != contentHeight) {
            RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
        }
    }
    if (g_hostWindow && IsWindow(g_hostWindow))
        SendMessageW(g_hostWindow, HOST_WM_CONTENT_HEIGHT, 0, contentHeight);
}

void CloseEmbeddedStepsEditor(bool save) {
    if (!g_stepsEditorOpen) return;
    if (save) {
        int len = GetWindowTextLengthW(g_stepsEdit);
        std::wstring text(static_cast<size_t>(len) + 1, L'\0');
        if (len > 0) {
            GetWindowTextW(g_stepsEdit, text.data(), len + 1);
            text.resize(static_cast<size_t>(len));
        } else text.clear();
        std::vector<Step> parsed;
        std::wstring error;
        if (!ParseEditorText(text, parsed, error)) {
            MessageBoxW(g_main, error.c_str(), L"Invalid macro steps", MB_ICONERROR);
            SetFocus(g_stepsEdit);
            return;
        }
        NormalizeStepTimestamps(parsed);
        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            if (g_stepsEditorPresetIndex < g_presets.size())
                g_presets[g_stepsEditorPresetIndex].steps = std::move(parsed);
        }
        SaveConfig();
    }

    if (g_stepsEdit) DestroyWindow(g_stepsEdit);
    if (g_stepsSave) DestroyWindow(g_stepsSave);
    if (g_stepsClose) DestroyWindow(g_stepsClose);
    g_stepsEdit = g_stepsSave = g_stepsClose = nullptr;
    g_stepsEditorOpen = false;

    SetControlVisible(g_btnEdit, true); SetControlVisible(g_lblSteps, true);
    EnableWindow(g_picker, TRUE);
    EnableWindow(g_btnNew, TRUE);
    EnableWindow(g_btnDelete, TRUE);
    EnableWindow(g_btnRename, TRUE);
    SetWarmEditorHostHeight(MAIN_H);
    RefreshMainText();
    LayoutMainControls();
    SetFocus(g_main);
    RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}

bool EditActivePreset() {
    if (g_stepsEditorOpen) return true;
    CancelPresetAction();
    if (g_playbackRunning.load(std::memory_order_acquire)) StopPlayback();

    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (g_presets.empty()) return false;
        g_stepsEditorPresetIndex = g_activePreset;
    }

    g_stepsEditorOpen = true;
    SetControlVisible(g_btnEdit, false); SetControlVisible(g_lblSteps, false);
    EnableWindow(g_picker, FALSE);
    EnableWindow(g_btnNew, FALSE);
    EnableWindow(g_btnDelete, FALSE);
    EnableWindow(g_btnRename, FALSE);

    const int contentHeight = MAIN_H + WARM_EDITOR_HEIGHT;
    SetWarmEditorHostHeight(contentHeight);

    std::wstring text;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (g_stepsEditorPresetIndex < g_presets.size())
            text = StepsToEditorText(g_presets[g_stepsEditorPresetIndex].steps);
    }

    g_stepsEdit = CreateWindowExW(0, L"EDIT", text.c_str(),
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN |
        WS_VSCROLL | WS_TABSTOP,
        WARM_EDITOR_TEXT_LEFT, WARM_EDITOR_TEXT_TOP, WARM_EDITOR_TEXT_WIDTH, WARM_EDITOR_TEXT_HEIGHT,
        g_main, nullptr, g_hInst, nullptr);
    if (!g_stepsEdit) {
        g_stepsEditorOpen = false;
        SetControlVisible(g_btnEdit, true); SetControlVisible(g_lblSteps, true);
        EnableWindow(g_picker, TRUE); EnableWindow(g_btnNew, TRUE);
        EnableWindow(g_btnDelete, TRUE); EnableWindow(g_btnRename, TRUE);
        SetWarmEditorHostHeight(MAIN_H);
        return false;
    }
    SetWindowTheme(g_stepsEdit, L"DarkMode_Explorer", nullptr);
    HRGN editorRegion = CreateRoundRectRgn(
        0, 0, WARM_EDITOR_TEXT_WIDTH + 1, WARM_EDITOR_TEXT_HEIGHT + 1, 12, 12);
    if (editorRegion) SetWindowRgn(g_stepsEdit, editorRegion, TRUE);
    if (!g_OldEditProc)
        g_OldEditProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_stepsEdit, GWLP_WNDPROC));
    SetWindowLongPtrW(g_stepsEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc));
    SendMessageW(g_stepsEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), FALSE);
    // Keep a uniform 5 px inset between the text and the editor edges.
    // The outer dark panel is also exactly 5 px beyond the editor control.
    RECT textMargins{ 8, 8, WARM_EDITOR_TEXT_WIDTH - 8, WARM_EDITOR_TEXT_HEIGHT - 8 };
    SendMessageW(g_stepsEdit, EM_SETRECTNP, 0, reinterpret_cast<LPARAM>(&textMargins));

    const int buttonsY = contentHeight - 65;
    g_stepsClose = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        255, buttonsY, 32, 32, g_main,
        reinterpret_cast<HMENU>(ID_EDITOR_CLOSE), g_hInst, nullptr);
    g_stepsSave = CreateWindowW(L"BUTTON", L"Save", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        183, buttonsY, 64, 32, g_main,
        reinterpret_cast<HMENU>(ID_EDITOR_SAVE), g_hInst, nullptr);
    if (g_stepsSave) SetWindowLongPtrW(g_stepsSave, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ButtonSubclassProc));
    if (g_stepsClose) SetWindowLongPtrW(g_stepsClose, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ButtonSubclassProc));
    SendMessageW(g_stepsEdit, EM_SETSEL, 0, 0);
    SetFocus(g_stepsEdit);
    RedrawWindow(g_main, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
    return true;
}

void RevealMainWindow(HWND hwnd) {
    if (!hwnd) return;
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
}

// -----------------------------------------------------------------------------
// Main window
// -----------------------------------------------------------------------------
LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_NCCREATE:
            g_main = hwnd;
            return TRUE;
        case WM_NCCALCSIZE: {
            if (wp == TRUE) return 0;
            break;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_LBUTTONDOWN: {
            HostBeginDrag();
            return 0;
        }
        case WM_CREATE: {
            ApplyCaptureExclusion(hwnd);
            ApplyDwmRounding(hwnd);

            g_hBgBrush = CreateSolidBrush(CLR_BG);
            g_hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
            g_hCardBrush = CreateSolidBrush(UG_CLR_CARD);

            g_hFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_hBoldFont = CreateFontW(15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_hSmallFont = CreateFontW(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_hHotkeyFont = CreateFontW(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

            auto applyFont = [&](HWND h) { if(h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), FALSE); };

            // Shared status geometry across WARM / GEAR / CLICK.
            g_lblStatus = CreateWindowW(L"STATIC", L"IDLE", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE | WS_CLIPSIBLINGS,
                                        28, 4, 96, 24, hwnd, nullptr, g_hInst, nullptr);
            SendMessageW(g_lblStatus, WM_SETFONT, reinterpret_cast<WPARAM>(g_hBoldFont), FALSE);

            // Hotkey chip (Record / Play) next to the status pill.
            g_lblHint = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE | WS_CLIPSIBLINGS,
                                      168, 4, 128, 24, hwnd, nullptr, g_hInst, nullptr);
            // The Engine hotkey chip is a primary status value, not helper text.
            // Keep it at the normal readable UI size instead of the 11 px caption font.
            SendMessageW(g_lblHint, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), FALSE);

            g_btnMinimize = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW | WS_CLIPSIBLINGS,
                                          206, 12, 28, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_MINIMIZE), g_hInst, nullptr);
            g_btnClose = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | BS_OWNERDRAW | WS_CLIPSIBLINGS,
                                       236, 12, 28, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_CLOSE), g_hInst, nullptr);

            g_picker = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                     33, 89, 142, 180, hwnd, reinterpret_cast<HMENU>(CTRL_PICKER), g_hInst, nullptr);
            SendMessageW(g_picker, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 26);
            SendMessageW(g_picker, CB_SETDROPPEDWIDTH, 190, 0);   // the list opens wider than the field, to the right
            SendMessageW(g_picker, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), FALSE);
            g_OldComboProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_picker, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ComboSubclassProc)));

            g_edtNewPreset = CreateWindowW(L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL,
                                           36, 96, 136, 18, hwnd, reinterpret_cast<HMENU>(ID_EDT_NEW_PRESET), g_hInst, nullptr);
            applyFont(g_edtNewPreset);
            if (!g_OldEditProc) g_OldEditProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_edtNewPreset, GWLP_WNDPROC));
            SetWindowLongPtrW(g_edtNewPreset, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc));

            g_lblDelPreset = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_ENDELLIPSIS,
                                           33, 89, 142, 32, hwnd, nullptr, g_hInst, nullptr);
            applyFont(g_lblDelPreset);

            g_btnNew = CreateWindowW(L"BUTTON", L"+", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                     183, 89, 32, 32, hwnd, reinterpret_cast<HMENU>(BTN_NEW), g_hInst, nullptr);
            g_btnDelete = CreateWindowW(L"BUTTON", L"-", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                        219, 89, 32, 32, hwnd, reinterpret_cast<HMENU>(BTN_DELETE), g_hInst, nullptr);
            g_btnRename = CreateWindowW(L"BUTTON", L"\x270E", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                        255, 89, 32, 32, hwnd, reinterpret_cast<HMENU>(BTN_RENAME), g_hInst, nullptr);

            g_lblRecord = CreateWindowW(L"STATIC", L"Record []", WS_CHILD | SS_LEFT | SS_CENTERIMAGE,
                                        20, 95, 160, 26, hwnd, nullptr, g_hInst, nullptr);
            if (g_hHotkeyFont) SendMessageW(g_lblRecord, WM_SETFONT, (WPARAM)g_hHotkeyFont, FALSE);
            else applyFont(g_lblRecord);
            g_btnRecord = CreateWindowW(L"BUTTON", L"Bind", WS_CHILD | BS_OWNERDRAW,
                                        202, 95, 60, 26, hwnd, reinterpret_cast<HMENU>(BTN_RECORD), g_hInst, nullptr);

            g_lblPlay = CreateWindowW(L"STATIC", L"Play []", WS_CHILD | SS_LEFT | SS_CENTERIMAGE,
                                      20, 127, 160, 26, hwnd, nullptr, g_hInst, nullptr);
            if (g_hHotkeyFont) SendMessageW(g_lblPlay, WM_SETFONT, (WPARAM)g_hHotkeyFont, FALSE);
            else applyFont(g_lblPlay);
            g_btnHotkeyPlay = CreateWindowW(L"BUTTON", L"Bind", WS_CHILD | BS_OWNERDRAW,
                                            202, 127, 60, 26, hwnd, reinterpret_cast<HMENU>(BTN_HK_PLAY), g_hInst, nullptr);


            g_lblSteps = CreateWindowW(L"STATIC", L"Macro steps", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                                       33, 195, 140, 32, hwnd, nullptr, g_hInst, nullptr);
            applyFont(g_lblSteps);
            g_btnEdit = CreateWindowW(L"BUTTON", L"Edit Steps", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                      187, 195, 100, 32, hwnd, reinterpret_cast<HMENU>(BTN_EDIT), g_hInst, nullptr);

            g_OldButtonProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_btnClose, GWLP_WNDPROC));
            EnumChildWindows(hwnd, [](HWND child, LPARAM param) -> BOOL {
                char cls[32] = { 0 };
                GetClassNameA(child, cls, sizeof(cls));
                if (_stricmp(cls, "BUTTON") == 0) {
                    SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ButtonSubclassProc));
                }
                return TRUE;
            }, 0);

            LayoutMainControls();
            return 0;
        }
        case WM_MEASUREITEM: {
            LPMEASUREITEMSTRUCT lpmis = reinterpret_cast<LPMEASUREITEMSTRUCT>(lp);
            if (lpmis->CtlID == CTRL_PICKER) {
                lpmis->itemHeight = 22;
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT lpdis = reinterpret_cast<LPDRAWITEMSTRUCT>(lp);
            if (lpdis->CtlID == CTRL_PICKER) {
                if (lpdis->itemID == static_cast<UINT>(-1)) return TRUE;
                
                // If it's the static display area of the closed combobox, do not fill with sharp rects
                if (lpdis->itemState & ODS_COMBOBOXEDIT) {
                    InvalidateRect(lpdis->hwndItem, nullptr, FALSE);
                    return TRUE;
                }

                bool isSelected = (lpdis->itemState & ODS_SELECTED) != 0;
                COLORREF bgColor = isSelected ? g_ugTheme.listSel : CLR_EDIT_BG;
                HBRUSH bgBrush = CreateSolidBrush(bgColor);
                FillRect(lpdis->hDC, &lpdis->rcItem, bgBrush);
                DeleteObject(bgBrush);
                
                SetBkMode(lpdis->hDC, TRANSPARENT);
                SetTextColor(lpdis->hDC, CLR_TEXT);
                
                HFONT oldFont = static_cast<HFONT>(SelectObject(lpdis->hDC, g_hFont));
                wchar_t buf[256] = { 0 };
                SendMessageW(lpdis->hwndItem, CB_GETLBTEXT, lpdis->itemID, reinterpret_cast<LPARAM>(buf));
                RECT textRc = lpdis->rcItem;
                textRc.left += 6;
                DrawTextW(lpdis->hDC, buf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(lpdis->hDC, oldFont);
                return TRUE;
            }

            if (lpdis->CtlType == ODT_BUTTON) {
                DrawGdiplusButton(lpdis);
                return TRUE;
            }
            break;
        }
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
            return TRUE;
        case UG_WM_THEME: {
            HBRUSH oldBg = g_hBgBrush, oldEdit = g_hEditBgBrush, oldCard = g_hCardBrush;
            g_hBgBrush = CreateSolidBrush(CLR_BG);
            g_hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
            g_hCardBrush = CreateSolidBrush(UG_CLR_CARD);
            if (oldBg) DeleteObject(oldBg);
            if (oldEdit) DeleteObject(oldEdit);
            if (oldCard) DeleteObject(oldCard);
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND hCtrl = reinterpret_cast<HWND>(lp);
            SetBkMode(hdc, TRANSPARENT);
            if (hCtrl == g_lblStatus) {
                std::wstring status = CurrentStatus();
                if (status == L"RUNNING") SetTextColor(hdc, g_ugTheme.ok);
                else if (status == L"RECORDING") SetTextColor(hdc, g_ugTheme.danger);
                else SetTextColor(hdc, CLR_TEXT_MUTED);
                return reinterpret_cast<LRESULT>(g_hEditBgBrush);
            }
            if (hCtrl == g_lblHint) {
                SetTextColor(hdc, CLR_TEXT_MUTED);
                return reinterpret_cast<LRESULT>(g_hEditBgBrush);
            }
            SetTextColor(hdc, CLR_TEXT);
            return reinterpret_cast<LRESULT>(g_hCardBrush);
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetBkColor(hdc, CLR_EDIT_BG);
            SetTextColor(hdc, CLR_TEXT);
            return reinterpret_cast<LRESULT>(g_hEditBgBrush);
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC screenDC = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            HDC hdc = CreateCompatibleDC(screenDC);
            HBITMAP paintBmp = CreateCompatibleBitmap(screenDC, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
            HGDIOBJ oldPaintBmp = SelectObject(hdc, paintBmp);
            {
            Graphics g(hdc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(CLR_BG), GetGValue(CLR_BG), GetBValue(CLR_BG)));
            g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);

            // Status pill and hotkey chip.
            UgDrawField(g, 16, 2, 120, 28, 14.0f);
            UgDrawField(g, 160, 2, 144, 28, 14.0f);

            // Preset card.
            UgDrawCard(g, UgUi::CardX, UgUi::PresetCardTop, UgUi::CardW, UgUi::CardHeight(1));
            UgDrawCaption(g, UgUi::InnerX, UgUi::PresetCardTop + 17, L"PRESET");
            UgDrawField(g, UgUi::InnerX, UgUi::PresetRowY, UgUi::PresetComboW, UgUi::RowH);

            // Macro card; it grows to hold the embedded step editor.
            const int macroH = g_stepsEditorOpen ? (UgUi::CardHeight(1) + 200) : UgUi::CardHeight(1);
            UgDrawCard(g, UgUi::CardX, UgUi::NextCardTop, UgUi::CardW, macroH);
            UgDrawCaption(g, UgUi::InnerX, UgUi::NextCardTop + 17, g_stepsEditorOpen ? L"EDIT STEPS" : L"MACRO");
            if (g_stepsEditorOpen)
                UgDrawField(g, WARM_EDITOR_TEXT_LEFT, WARM_EDITOR_TEXT_TOP, WARM_EDITOR_TEXT_WIDTH, WARM_EDITOR_TEXT_HEIGHT, 6.0f);

            }
            BitBlt(screenDC, ps.rcPaint.left, ps.rcPaint.top,
                   ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                   hdc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            SelectObject(hdc, oldPaintBmp);
            DeleteObject(paintBmp);
            DeleteDC(hdc);
            EndPaint(hwnd, &ps);
            break;
        }
        case WM_COMMAND: {
            if (g_stepsEditorOpen && LOWORD(wp) == ID_EDITOR_SAVE) {
                CloseEmbeddedStepsEditor(true);
                return 0;
            }
            if (g_stepsEditorOpen && LOWORD(wp) == ID_EDITOR_CLOSE) {
                CloseEmbeddedStepsEditor(false);
                return 0;
            }
            if (lp == reinterpret_cast<LPARAM>(g_picker)) {
                if (HIWORD(wp) == CBN_DROPDOWN) {
                    g_ComboPresetOpen = true;
                    COMBOBOXINFO cbi{ sizeof(cbi) };
                    if (GetComboBoxInfo(g_picker, &cbi) && cbi.hwndList) {
                        ApplyCaptureExclusion(cbi.hwndList);
                        SetWindowTheme(cbi.hwndList, L"DarkMode_Explorer", nullptr);
                        ApplyDwmRounding(cbi.hwndList);
                        SendMessageW(cbi.hwndList, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), TRUE);

                        WNDPROC currentProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC));
                        if (currentProc != ListSubclassProc) {
                            SetWindowLongPtrW(cbi.hwndList, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(currentProc));
                            SetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ListSubclassProc));
                        }
                    }
                    InvalidateRect(g_picker, nullptr, FALSE);
                    UpdateWindow(g_picker);
                } else if (HIWORD(wp) == CBN_CLOSEUP) {
                    g_ComboPresetOpen = false;
                    InvalidateRect(g_picker, nullptr, FALSE);
                    UpdateWindow(g_picker);
                } else if (HIWORD(wp) == CBN_SELCHANGE) {
                    int sel = static_cast<int>(SendMessageW(g_picker, CB_GETCURSEL, 0, 0));
                    if (sel != CB_ERR) {
                        std::lock_guard<std::mutex> lock(g_stateMutex);
                        g_activePreset = static_cast<size_t>(sel);
                    }
                    RefreshMainText();
                    SaveConfig();
                    // Shift focus to main window to prevent ComboBox from drawing rectangular focus borders
                    SetFocus(hwnd);
                    InvalidateRect(g_picker, nullptr, FALSE);
                    return 0;
                }
            }
            switch (LOWORD(wp)) {
                case ID_BTN_MINIMIZE:
                case ID_BTN_CLOSE:
                    return 0;
                case BTN_NEW: {
                    bool isActionActive = (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset);
                    if (isActionActive) {
                        CancelPresetAction();
                        return 0;
                    }
                    if (g_recording.load(std::memory_order_acquire) || g_playbackRunning.load(std::memory_order_acquire)) return 0;
                    g_CreatingPreset = true;
                    LayoutMainControls();
                    SetWindowTextW(g_edtNewPreset, L"");
                    SetFocus(g_edtNewPreset);
                    InvalidateWarmPresetArea(hwnd);
                    return 0;
                }
                case BTN_DELETE: {
                    if (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset) return 0;
                    if (g_recording.load(std::memory_order_acquire) || g_playbackRunning.load(std::memory_order_acquire)) return 0;
                    std::wstring curName;
                    {
                        std::lock_guard<std::mutex> lock(g_stateMutex);
                        if (!g_presets.empty() && g_activePreset < g_presets.size()) {
                            curName = g_presets[g_activePreset].name;
                        }
                    }
                    if (curName.empty()) return 0;
                    {
                        std::lock_guard<std::mutex> lock(g_stateMutex);
                        if (g_presets.size() <= 1) return 0;
                    }
                    g_DeletingPreset = true;
                    SetWindowTextW(g_lblDelPreset, (L"Delete \"" + curName + L"\"?").c_str());
                    LayoutMainControls();
                    InvalidateWarmPresetArea(hwnd);
                    return 0;
                }
                case BTN_RENAME: {
                    if (g_DeletingPreset) {
                        g_DeletingPreset = false;
                        {
                            std::lock_guard<std::mutex> lock(g_stateMutex);
                            if (g_presets.size() > 1) {
                                g_presets.erase(g_presets.begin() + static_cast<std::ptrdiff_t>(g_activePreset));
                                g_activePreset = std::min(g_activePreset, g_presets.size() - 1);
                                SortPresets();
                            }
                        }
                        SaveConfig();
                        LayoutMainControls();
                        RefreshMainText();
                        SetFocus(g_main);
                        InvalidateWarmPresetArea(hwnd);
                        return 0;
                    }
                    if (g_CreatingPreset) {
                        wchar_t buf[128]{};
                        GetWindowTextW(g_edtNewPreset, buf, static_cast<int>(std::size(buf)));
                        std::wstring name = NormalizeClassSortString(Trim(buf));
                        if (!name.empty() && IsValidPresetName(name)) {
                            bool exists = false;
                            {
                                std::lock_guard<std::mutex> lock(g_stateMutex);
                                for (const auto& p : g_presets) {
                                    if (_wcsicmp(p.name.c_str(), name.c_str()) == 0) {
                                        exists = true;
                                        break;
                                    }
                                }
                                if (!exists) {
                                    g_presets.push_back(Preset{name, {}});
                                    SortPresets();
                                    for (size_t i = 0; i < g_presets.size(); ++i) {
                                        if (_wcsicmp(g_presets[i].name.c_str(), name.c_str()) == 0) {
                                            g_activePreset = i;
                                            break;
                                        }
                                    }
                                }
                            }
                            if (!exists) SaveConfig();
                        }
                        g_CreatingPreset = false;
                        LayoutMainControls();
                        RefreshMainText();
                        SetFocus(g_main);
                        InvalidateWarmPresetArea(hwnd);
                        return 0;
                    }
                    if (g_RenamingPreset) {
                        wchar_t buf[128]{};
                        GetWindowTextW(g_edtNewPreset, buf, static_cast<int>(std::size(buf)));
                        std::wstring name = NormalizeClassSortString(Trim(buf));
                        std::wstring curName;
                        size_t idx = 0;
                        {
                            std::lock_guard<std::mutex> lock(g_stateMutex);
                            if (!g_presets.empty() && g_activePreset < g_presets.size()) {
                                idx = g_activePreset;
                                curName = g_presets[idx].name;
                            }
                        }
                        if (!name.empty() && IsValidPresetName(name) && _wcsicmp(name.c_str(), curName.c_str()) != 0) {
                            bool exists = false;
                            {
                                std::lock_guard<std::mutex> lock(g_stateMutex);
                                for (size_t i = 0; i < g_presets.size(); ++i) {
                                    if (i != idx && _wcsicmp(g_presets[i].name.c_str(), name.c_str()) == 0) {
                                        exists = true;
                                        break;
                                    }
                                }
                                if (!exists) {
                                    g_presets[idx].name = name;
                                    SortPresets();
                                    for (size_t i = 0; i < g_presets.size(); ++i) {
                                        if (_wcsicmp(g_presets[i].name.c_str(), name.c_str()) == 0) {
                                            g_activePreset = i;
                                            break;
                                        }
                                    }
                                }
                            }
                            if (!exists) SaveConfig();
                        }
                        g_RenamingPreset = false;
                        LayoutMainControls();
                        RefreshMainText();
                        SetFocus(g_main);
                        InvalidateWarmPresetArea(hwnd);
                        return 0;
                    }
                    if (g_recording.load(std::memory_order_acquire) || g_playbackRunning.load(std::memory_order_acquire)) return 0;
                    std::wstring curName;
                    {
                        std::lock_guard<std::mutex> lock(g_stateMutex);
                        if (!g_presets.empty() && g_activePreset < g_presets.size()) {
                            curName = g_presets[g_activePreset].name;
                        }
                    }
                    if (curName.empty()) return 0;
                    g_RenamingPreset = true;
                    LayoutMainControls();
                    SetWindowTextW(g_edtNewPreset, curName.c_str());
                    SetFocus(g_edtNewPreset);
                    int textLen = static_cast<int>(curName.length());
                    SendMessageW(g_edtNewPreset, EM_SETSEL, textLen, textLen);
                    InvalidateWarmPresetArea(hwnd);
                    return 0;
                }
                case BTN_HK_PLAY:
                    BeginHotkeyListen(ListenTarget::Playback);
                    return 0;
                case BTN_RECORD:
                    BeginHotkeyListen(ListenTarget::Record);
                    return 0;
                case BTN_EDIT:
                    EditActivePreset();
                    return 0;
            }
            return 0;
        }
        case WM_APP_START_RECORD:
            BeginRecording();
            RefreshMainText();
            return 0;
        case WM_APP_PLAYBACK_FINISHED:
            RefreshMainText();
            UpdateStatusLabel();
            return 0;
        case WM_APP_HOTKEY:
            if (wp == HOTKEY_PLAY_ID) {
                if (g_recording.load(std::memory_order_acquire)) return 0;
                if (g_playbackRunning.load(std::memory_order_acquire)) StopPlayback();
                else StartPlayback();
                return 0;
            }
            if (wp == HOTKEY_RECORD_ID) {
                if (g_recording.load(std::memory_order_acquire)) StopRecording(true);
                else BeginRecording();
                RefreshMainText();
                return 0;
            }
            return 0;
        case WM_KEYDOWN:
            if (g_stepsEditorOpen && wp == VK_ESCAPE) {
                CloseEmbeddedStepsEditor(false);
                return 0;
            }
            break;
        case WM_CLOSE:
            CancelHotkeyListen();
            CancelPresetAction();
            if (g_recording.load(std::memory_order_acquire)) StopRecording(false);
            StopPlayback();
            SaveConfig();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_hBgBrush) DeleteObject(g_hBgBrush);
            if (g_hEditBgBrush) DeleteObject(g_hEditBgBrush);
            if (g_hFont) DeleteObject(g_hFont);
            if (g_hBoldFont) DeleteObject(g_hBoldFont);
            if (g_hSmallFont) DeleteObject(g_hSmallFont);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// -----------------------------------------------------------------------------
// Class registration
// -----------------------------------------------------------------------------
LRESULT CALLBACK EditorWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

bool RegisterClasses() {
    auto registerClass = [&](const wchar_t* name, WNDPROC proc, HBRUSH brush = nullptr, UINT style = 0) {
        WNDCLASSW wc{};
        wc.style = style;
        wc.lpfnWndProc = proc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APPICON));
        if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hbrBackground = brush;
        wc.lpszClassName = name;
        return RegisterClassW(&wc) != 0;
    };
    if (!registerClass(kMainClass, MainWndProc, nullptr)) return false;
    return true;
}

// -----------------------------------------------------------------------------
// Entry point
// -----------------------------------------------------------------------------
int WINAPI AppMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    g_hInst = hInstance;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    if (!g_hostWindow && !IsProcessElevated()) {
        if (EnsureElevated()) return 0;
        return 0;
    }

    g_configPath = GetConfigPath();
    if (g_configPath.empty()) {
        MessageBoxW(nullptr, L"Unable to determine the application directory.",
                    L"Macro Studio", MB_ICONERROR);
        return 1;
    }
    g_appDir = g_configPath.parent_path();
    if (!EnsureConfigFileExists()) {
        MessageBoxW(nullptr, L"Unable to create or write MacroConfig.ini.\n\n"
                           L"The program tried the Config folder beside the executable and the current user's LocalAppData folder, but neither location is writable.\n\n"
                           L"Move the application to a writable folder or check Windows folder permissions.",
                    L"Macro Studio", MB_ICONERROR);
        return 1;
    }

    timeBeginPeriod(1);

    GdiplusStartupInput gdiplusInput{};
    if (GdiplusStartup(&g_gdiplusToken, &gdiplusInput, nullptr) != Ok) {
        timeEndPeriod(1);
        return 1;
    }

    LoadConfig();

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    if (!RegisterClasses()) {
        GdiplusShutdown(g_gdiplusToken);
        timeEndPeriod(1);
        return 1;
    }

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int spawnX = std::max(10, (screenW - MAIN_W) / 2);
    int spawnY = std::max(10, (screenH - MAIN_H) / 2);

    g_main = CreateWindowExW(WND_EX_STYLE,
                             kMainClass, L"",
                             WND_STYLE,
                             0, HOST_BAR_H, MAIN_W, MAIN_H,
                             g_hostWindow, nullptr, g_hInst, nullptr);
    g_moduleWindows[0] = g_main;
    if (!g_main) {
        GdiplusShutdown(g_gdiplusToken);
        timeEndPeriod(1);
        return 1;
    }
    
    g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHookProc, g_hInst, 0);

    ShowWindow(g_main, (!g_hostWindow || g_activeModule.load()==0) && nCmdShow != SW_HIDE ? SW_SHOWNOACTIVATE : SW_HIDE);
    RefreshMainText();
    RedrawWindow(g_main, nullptr, nullptr,
        RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_PAGE_READY, 0, 0);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    StopPlayback();
    StopRecording(false);
    
    if (g_keyboardHook) {
        UnhookWindowsHookEx(g_keyboardHook);
        g_keyboardHook = nullptr;
    }
    
    if (g_main) DestroyWindow(g_main);
    GdiplusShutdown(g_gdiplusToken);
    timeEndPeriod(1);
    return 0;
}

} // namespace app


} // namespace WarmUpModule
