#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <propidl.h>
#include <gdiplus.h>
#include <uxtheme.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <immintrin.h>

#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <memory>
#include <cwchar>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cmath>
#include <array>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <utility>
#include <stdexcept>
#include <limits>
#include <map>
#include <set>
#include <random>


// =============================================================================
// Общие константы главного окна и сообщений между модулями
// =============================================================================
inline HWND g_hostWindow = nullptr;
inline HWND g_moduleWindows[3] = { nullptr, nullptr, nullptr }; // 0 WarmUp, 1 Gear, 2 Clicker
inline DWORD g_moduleThreadIds[3] = {};
inline HANDLE g_moduleThreads[3] = {};
inline std::atomic<int> g_activeModule{0};

constexpr int HOST_BAR_H = 56;
constexpr int HOST_W = 320;
constexpr int HOST_WARM_H = 260;
constexpr int HOST_GEAR_H = 560;
constexpr int HOST_CLICK_H = 342;

constexpr UINT HOST_WM_PAGE_READY        = WM_APP + 0x530;
constexpr UINT HOST_WM_CONTENT_HEIGHT    = WM_APP + 0x531;
constexpr UINT HOST_WM_TOGGLE_VISIBILITY = WM_APP + 0x532;
constexpr UINT HOST_WM_REFRESH_SETTINGS  = WM_APP + 0x533;
constexpr UINT HOST_WM_BEGIN_DRAG        = WM_APP + 0x534;
constexpr UINT HOST_WM_SET_CAPTURE_MODE  = WM_APP + 0x535;
constexpr UINT UG_WM_THEME               = WM_APP + 0x3A2;

inline std::atomic<bool> g_screenshotMode{false};
constexpr DWORD UG_WDA_EXCLUDEFROMCAPTURE = 0x00000011;

void ApplyCaptureAffinity(HWND hwnd);
void HostToggleVisibility();
void HostBeginDrag();

// Реализованы в main.cpp
void UgSetTheme(bool dark);
void HostSelectModule(int index);

// =============================================================================
// Вспомогательные функции UI и разметки
// =============================================================================
bool ComboItemsMatch(HWND combo, const std::vector<std::wstring>& items);
void SyncComboItems(HWND combo, const std::vector<std::wstring>& items, int selection);
bool SetTextIfChanged(HWND control, const std::wstring& value);
bool SetTextIfChangedA(HWND control, const std::string& value);

struct LayoutDirtyTracker {
    HWND parent = nullptr;
    bool any = false;
    RECT rc{ 0, 0, 0, 0 };
};
inline thread_local LayoutDirtyTracker t_layoutDirty;

struct ScopedLayoutPaint {
    HWND wnd;
    LayoutDirtyTracker saved;
    explicit ScopedLayoutPaint(HWND w);
    ~ScopedLayoutPaint();
};

void LayoutDirtyUnion(const RECT& r);
bool SetControlVisible(HWND control, bool visible);
bool SetWindowBoundsIfChanged(HWND control, int x, int y, int w, int h);
void SetFontIfChanged(HWND control, HFONT font);

// =============================================================================
// Единая система дизайна и палитра тем (Dark / Light)
// =============================================================================
struct UgTheme {
    bool dark = true;
    COLORREF bg{}, card{}, field{}, border{}, text{}, textStrong{}, muted{}, dim{}, listSel{};
    COLORREF ok{}, warn{}, danger{};
    Gdiplus::Color bgC, cardC, fieldC, borderC, textC, textStrongC, mutedC, dimC;
    Gdiplus::Color btnTop[3], btnBot[3], btnBorder[3];
    Gdiplus::Color btnDisTop, btnDisBot, btnDisBorder;
    Gdiplus::Color icon[3];
    Gdiplus::Color soft, softBorder, hoverTint;
    Gdiplus::Color toggleOnTrack, toggleOffKnob, toggleOnKnob;
};

inline UgTheme g_ugTheme;

void UgApplyTheme(bool dark);
bool UgLoadThemeFromDisk();
void UgSaveThemeToDisk(bool dark);

#define UG_CLR_CARD     (g_ugTheme.card)
#define UG_CLR_FIELD    (g_ugTheme.field)
#define UG_CLR_MUTED    (g_ugTheme.muted)
#define CLR_BG          (g_ugTheme.bg)
#define CLR_EDIT_BG     (g_ugTheme.field)
#define CLR_TEXT        (g_ugTheme.text)
#define CLR_TEXT_MUTED  (g_ugTheme.muted)
#define CLR_BTN_TEXT    (g_ugTheme.text)

namespace UgUi {
    constexpr int CardX = 16, CardW = 288;
    constexpr int InnerX = 33, InnerW = 254, InnerR = 287;
    constexpr int RowH = 32, Gap = 8, CapH = 16, CardGap = 16, StatusH = 32;
    constexpr int FirstRowDy = 41;
    constexpr int CardChrome = 34;
    constexpr int PresetCardTop = StatusH + CardGap;             // 48
    constexpr int PresetRowY = PresetCardTop + FirstRowDy;       // 89
    constexpr int PresetComboW = 142;
    constexpr int NextCardTop = PresetCardTop + 90 + CardGap;    // 154
    constexpr int CardHeight(int rows) { return CardChrome + CapH + Gap + rows * RowH + (rows - 1) * Gap; }
    constexpr int RowY(int cardTop, int idx) { return cardTop + FirstRowDy + idx * (RowH + Gap); }
}

Gdiplus::GraphicsPath* UgRoundPath(float x, float y, float w, float h, float r);
void UgFillSoft(Gdiplus::Graphics& g, Gdiplus::GraphicsPath* p);
void UgDrawMatteButton(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, bool hovered, bool pressed, bool disabled = false, bool ghost = false, bool quiet = false);
void UgApplyMatteWindowChrome(HWND hwnd, bool dark);
void UgDrawTrashIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgDrawPlusIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgDrawMinusIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgDrawPencilIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgDrawChevronIcon(Gdiplus::Graphics& g, float w, float h, bool up, const Gdiplus::Color& col);
void UgDrawCopyIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgDrawPasteIcon(Gdiplus::Graphics& g, float w, float h, const Gdiplus::Color& col);
void UgOpenCustomDropdown(HWND combo);
bool UgIsDropdownOpen(HWND combo);
float UgLiquidEase(float t);
float UgLiquidStretch(float t, float maxStretch = 12.0f);
Gdiplus::Color UgColor(COLORREF c);
void UgDrawCard(Gdiplus::Graphics& g, int x, int y, int w, int h);
void UgDrawField(Gdiplus::Graphics& g, int x, int y, int w, int h, float r = 8.0f);
void UgDrawOutline(Gdiplus::Graphics& g, int x, int y, int w, int h, float r = 8.0f);
void UgDrawCaption(Gdiplus::Graphics& g, int x, int y, const wchar_t* text);
void UgDrawUnit(Gdiplus::Graphics& g, int fieldX, int fieldY, int fieldW, const wchar_t* text);
Gdiplus::Color UgLerpColor(const Gdiplus::Color& a, const Gdiplus::Color& b, float t);

// Renders a window's WM_PAINT into an off-screen bitmap and copies only the invalid part to the screen.
template <class Fn>
void UgPaintBuffered(HWND hwnd, Fn&& draw) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int w = std::max<int>(1, rc.right - rc.left);
    const int h = std::max<int>(1, rc.bottom - rc.top);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = mem ? CreateCompatibleBitmap(dc, w, h) : nullptr;
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        draw(mem);
        BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
               mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(mem, old);
    } else {
        draw(dc);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// =============================================================================
// Общие конвертеры UTF-8 <-> wide, используемые всеми модулями
// =============================================================================
inline std::string W2S(const std::wstring& w) {
    if (w.empty()) return std::string();
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string res(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &res[0], sz, NULL, NULL);
    return res;
}

inline std::wstring S2W(const std::string& s) {
    if (s.empty()) return std::wstring();
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring res(sz, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &res[0], sz);
    return res;
}

// =============================================================================
// Общая работа с папкой Config, General.ini и сортировкой пресетов
// =============================================================================
std::filesystem::path GetSharedConfigDirW();
std::filesystem::path GetGeneralIniPath();
std::vector<std::pair<std::string, std::string>> ReadGeneralIniSection(const std::string& sectionName);
bool WriteGeneralIniSection(const std::string& sectionName,
                            const std::vector<std::pair<std::string, std::string>>& values);
std::wstring NormalizeClassPresetNameW(const std::wstring& name);
bool ComparePresetNamesW(const std::wstring& a, const std::wstring& b);
