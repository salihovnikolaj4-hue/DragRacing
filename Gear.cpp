#include "Gear.h"
#include "Needle.h"
#include "Clicker.h"
#include "WarmUp.h"

namespace GearModule {

// Forward declarations used by the Needle profile persistence/UI.
std::string W2S(const std::wstring& w);
std::wstring S2W(const std::string& s);
std::wstring NormalizeClassSortString(const std::wstring& s);
bool CompareClassPresetsW(const std::wstring& a, const std::wstring& b);



#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uxtheme.lib")

#ifndef GR_WDA_EXCLUDEFROMCAPTURE
#define GR_WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#define GR_MAX_GEARS 10
#define GR_ID_BTN_RUN 100
#define GR_ID_BTN_BIND 101
#define GR_ID_BTN_BIND_HIDE 110
#define GR_ID_BTN_PICK 102
#define GR_ID_BTN_ADD_GEAR 103
#define GR_ID_BTN_SUB_GEAR 104
#define GR_ID_CMB_PRESET 105
#define GR_ID_BTN_NEW_PRESET 106
#define GR_ID_BTN_DEL_PRESET 107
#define GR_ID_EDT_NEW_PRESET 108
#define GR_ID_BTN_REN_PRESET 111
#define GR_ID_BTN_SETTINGS 112
#define GR_ID_BTN_BACK 113
#define GR_ID_EDT_STUCK_TIMEOUT 115
#define GR_ID_EDT_KEY_HOLD 116
#define GR_ID_EDT_START_DELAY 125
#define GR_ID_BTN_QUICK_EDIT 126
#define GR_ID_BTN_BIND_QUICK_EDIT 127
#define GR_ID_BTN_BIND_GEAR_SHIFT 1260
#define GR_ID_BTN_CLOSE 128
#define GR_ID_BTN_MINIMIZE 129
#define GR_ID_BTN_WARM_RECORD 133
#define GR_ID_BTN_WARM_PLAY 134
#define GR_ID_BTN_CLICK_ENGINE 135
#define GR_ID_START_UP 131
#define GR_ID_START_DN 132

#define GR_ID_CMB_LAMP_PRESET 117
#define GR_ID_BTN_NEW_LAMP 118
#define GR_ID_BTN_DEL_LAMP 119
#define GR_ID_BTN_REN_LAMP 120
#define GR_ID_EDT_NEW_LAMP 121
#define GR_ID_BTN_PICK_START 124
#define GR_ID_BTN_BIND_SNIP 1250


#define GR_ID_BTN_MODE 1360
#define GR_ID_BTN_MODE_NEEDLE 1369
#define GR_ID_BTN_NEEDLE_ROI 1361
#define GR_ID_BTN_NEEDLE_START 1362
#define GR_ID_CMB_NEEDLE_PRESET 1363
#define GR_ID_BTN_NEW_NEEDLE 1364
#define GR_ID_BTN_DEL_NEEDLE 1365
#define GR_ID_BTN_REN_NEEDLE 1366
#define GR_ID_EDT_NEW_NEEDLE 1367
#define GR_ID_EDT_NEEDLE_DURATION 1368
#define GR_ID_NEEDLE_THRESHOLD_BASE 1370
#define GR_ID_NEEDLE_UP_BASE 1380
#define GR_ID_NEEDLE_DN_BASE 1390
#define GR_ID_BTN_SCREENSHOT_MODE 1400
#define GR_ID_BTN_KEYHOLD_DN 1401
#define GR_ID_BTN_KEYHOLD_UP 1402
#define GR_ID_BTN_STUCK_DN 1403
#define GR_ID_BTN_STUCK_UP 1404
#define GR_ID_BTN_TAB_HOTKEYS 1405
#define GR_ID_BTN_TAB_GEAR 1406
#define GR_ID_BTN_TAB_GENERAL 1407
#define GR_ID_BTN_THEME_DARK 1408
#define GR_ID_BTN_THEME_LIGHT 1409
#define GR_ID_BTN_COPY_PRESET 1410
#define GR_ID_BTN_PASTE_PRESET 1411

#define GR_ID_GEAR_CHK_BASE 200
#define GR_ID_GEAR_EDT_BASE 300
#define GR_ID_GEAR_UP_BASE 400
#define GR_ID_GEAR_DN_BASE 500

#define GR_TIMER_ARROW_REPEAT 999

#define GR_WM_UPDATE_UI (WM_USER + 1)
#define GR_WM_UPDATE_STATUS (WM_USER + 2)
#define GR_WM_START_SNIP (WM_USER + 3)
#define GR_WM_BINDING_SAVED (WM_USER + 4)

const DWORD WND_STYLE = WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
const DWORD WND_EX_STYLE = 0;


struct Gear {
    double delay;
};

struct Preset {
    std::wstring name;
    double startDelayMs = 0.0;
    std::vector<Gear> gears;
};

struct LampProfile {
    std::wstring name;
    int targetX = 0;
    int targetY = 0;
    COLORREF targetColor = RGB(0, 0, 0);

    int startX = 0;
    int startY = 0;
    int startW = 0;
    int startH = 0;
    std::vector<COLORREF> startTemplate;
};

enum MacroDisplayStatus {
    STATUS_WAITING_LAUNCH = 0,
    STATUS_WAITING_START = 1,
    STATUS_RUNNING = 2
};

std::atomic<int> g_CurrentStatus{ STATUS_WAITING_LAUNCH };
std::atomic<int> g_CurrentGearIndexAtomic{ 0 };

HWND hMainWnd;
HWND hLblRun, hBtnBind, hBtnPick, hBtnAdd, hBtnSub, hBtnCopyPreset = nullptr, hBtnPastePreset = nullptr;
static ULONGLONG g_copyFeedbackUntilMs = 0, g_pasteFeedbackUntilMs = 0;
static constexpr UINT GR_TIMER_CLIP_FEEDBACK = 1997;
HWND hLblHide, hBtnBindHide;
HWND hLblQuickEdit, hBtnBindQuickEdit;
HWND hLblGearShift, hBtnBindGearShift;
HWND hBtnClose, hBtnMinimize;
HWND hCmbPreset, hBtnNewPreset, hBtnDelPreset, hBtnRenPreset, hEdtNewPreset, hLblDelPreset;
HWND hLblStartDelay, hEdtStartDelay, hStartBtnUp, hStartBtnDn;
HWND hGearLbl[GR_MAX_GEARS], hGearEdt[GR_MAX_GEARS];
HWND hGearBtnUp[GR_MAX_GEARS], hGearBtnDn[GR_MAX_GEARS];
HWND hStatusLbl;
HWND hBtnPickStart, hBtnBindSnip;
HWND hBtnSettings, hBtnBack;
HWND hLblWarmRecord, hBtnWarmRecord, hLblWarmPlay, hBtnWarmPlay;
HWND hLblClickEngine, hBtnClickEngine;
HWND hLblScreenshotMode = nullptr, hBtnScreenshotMode = nullptr;
HWND hBtnKeyHoldDn = nullptr, hBtnKeyHoldUp = nullptr, hBtnStuckDn = nullptr, hBtnStuckUp = nullptr;
// Settings: inner tab strip (Hotkeys / Gear / General), theme switch and their labels.
HWND hBtnTabHotkeys = nullptr, hBtnTabGear = nullptr, hBtnTabGeneral = nullptr;
HWND hBtnThemeDark = nullptr, hBtnThemeLight = nullptr, hLblStartArea = nullptr, hLblTheme = nullptr;
int g_SettingsTab = 0;
HWND hLblStuckTimeout, hEdtStuckTimeout;
HWND hLblKeyHold, hEdtKeyHold;

HWND hInfoLbl, hStartInfoLbl;
HWND hCmbLampPreset, hEdtNewLamp, hBtnNewLamp, hBtnDelLamp, hBtnRenLamp, hLblDelLamp;

HWND hBtnGearMode = nullptr, hBtnGearModeNeedle = nullptr, hLblGearMode = nullptr, hLblNeedleROI = nullptr, hBtnNeedleROI = nullptr;
HWND hLblNeedleStart = nullptr, hBtnNeedleStart = nullptr, hLblNeedleDuration = nullptr, hEdtNeedleDuration = nullptr;
HWND hCmbNeedlePreset = nullptr, hEdtNewNeedle = nullptr, hLblDelNeedle = nullptr;
HWND hBtnNewNeedle = nullptr, hBtnDelNeedle = nullptr, hBtnRenNeedle = nullptr;
HWND hNeedleThresholdLbl[10]{}, hNeedleThresholdEdt[10]{};
HWND hNeedleThresholdUp[10]{}, hNeedleThresholdDn[10]{};
bool g_NeedleMode = false;
static constexpr UINT GR_TIMER_UI_ANIMATION = 1998;
static constexpr ULONGLONG GR_MODE_ANIMATION_MS = 380;
static constexpr ULONGLONG GR_SCREENSHOT_ANIMATION_MS = 220;
static bool g_modeAnimFromNeedle = false;
static ULONGLONG g_modeAnimStart = 0;
static bool g_screenshotAnimFrom = false;
static ULONGLONG g_screenshotAnimStart = 0;
static constexpr ULONGLONG GR_TAB_ANIMATION_MS = 380;
static constexpr ULONGLONG GR_THEME_ANIMATION_MS = 380;
static int g_tabAnimFrom = 0;
static ULONGLONG g_tabAnimStart = 0;
static int g_themeAnimFrom = 0;
static ULONGLONG g_themeAnimStart = 0;
static float GearUiAnimationProgress(ULONGLONG start, ULONGLONG durationMs) {
    if (!start) return 1.0f;
    const float t = std::clamp(static_cast<float>(GetTickCount64() - start) / static_cast<float>(durationMs), 0.0f, 1.0f);
    return 0.5f - 0.5f * std::cos(t * 3.14159265358979323846f);
}
static void StartGearUiAnimation(HWND wnd) {
    if (!wnd || !IsWindow(wnd)) return;
    SetTimer(wnd, GR_TIMER_UI_ANIMATION, 8, nullptr);
    if (hBtnGearMode) InvalidateRect(hBtnGearMode, nullptr, FALSE);
    if (hBtnGearModeNeedle) InvalidateRect(hBtnGearModeNeedle, nullptr, FALSE);
    if (hBtnScreenshotMode) InvalidateRect(hBtnScreenshotMode, nullptr, FALSE);
    for (HWND cell : { hBtnTabHotkeys, hBtnTabGear, hBtnTabGeneral, hBtnThemeDark, hBtnThemeLight })
        if (cell) InvalidateRect(cell, nullptr, FALSE);
}
bool g_NeedleCreating = false, g_NeedleRenaming = false, g_NeedleDeleting = false;
bool g_NeedlePickROI = false, g_NeedlePickStart = false;
int g_NeedleSelectionMode = 0; // 1 tachometer ROI, 2 start indicator
struct NeedleGearPreset {
    std::wstring name = L"Default";
    double startDelayMs = 0.0;
    int gearCount = 5;
    std::array<double,10> thresholds{{6500,7000,7500,8000,8500,9000,9500,10000,10500,11000}};
};

struct NeedleAreaPreset {
    std::wstring name = L"Default";
    double pressDurationMs = 15.0;
    int roiX=0, roiY=0;
    bool hasROI=false;
    int startX=0, startY=0, startW=0, startH=0;
    std::vector<COLORREF> startTemplate;
    bool calibrationValid=false;
    int calibrationCx=135, calibrationCy=135, calibrationRadius=108;
    double calibrationZeroAngle=0.0, calibrationSweepSpan=0.0;
    int calibrationSweepDir=1;
    std::array<double,23> calibrationTickAngles{};
};

std::vector<NeedleGearPreset> g_NeedleGearProfiles{{}};
std::wstring g_CurrentNeedleGearPresetName = L"Default";

std::vector<NeedleAreaPreset> g_NeedleAreaProfiles{{}};
std::wstring g_CurrentNeedleAreaPresetName = L"Default";

NeedleGearPreset& GetCurrentNeedleGearPreset() {
    for (auto& p : g_NeedleGearProfiles) if (p.name == g_CurrentNeedleGearPresetName) return p;
    if (g_NeedleGearProfiles.empty()) g_NeedleGearProfiles.push_back({});
    return g_NeedleGearProfiles.front();
}

NeedleAreaPreset& GetCurrentNeedleAreaPreset() {
    for (auto& p : g_NeedleAreaProfiles) if (p.name == g_CurrentNeedleAreaPresetName) return p;
    if (g_NeedleAreaProfiles.empty()) g_NeedleAreaProfiles.push_back({});
    return g_NeedleAreaProfiles.front();
}

static std::filesystem::path GetNeedleGearFile() {
    return GetSharedConfigDirW() / L"Gear" / L"GearNeedlePreset.ini";
}
static std::filesystem::path GetNeedleAreasFile() {
    return GetSharedConfigDirW() / L"Gear" / L"AreasNeedlePreset.ini";
}
static std::filesystem::path GetNeedleStartBmpFile(const std::wstring& presetName) {
    std::wstring safe = presetName;
    for (wchar_t& ch : safe)
        if (ch < 32 || ch == L'<' || ch == L'>' || ch == L':' || ch == L'"' ||
            ch == L'/' || ch == L'\\' || ch == L'|' || ch == L'?' || ch == L'*') ch = L'_';
    while (!safe.empty() && (safe.back() == L'.' || safe.back() == L' ')) safe.pop_back();
    if (safe.empty()) safe = L"Default";
    if (safe.size() > 100) safe.resize(100);
    return GetSharedConfigDirW() / L"Gear" / L"NeedleStart" / (L"Needle Start_" + safe + L".bmp");
}
static bool SaveNeedleStartBitmaps() {
    std::error_code ec;
    const auto dir = GetSharedConfigDirW() / L"Gear" / L"NeedleStart";
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    for (const auto& p : g_NeedleAreaProfiles) {
        const int w=p.startW, h=p.startH;
        if (w<=0 || h<=0 || p.startTemplate.size() != static_cast<size_t>(w)*h) {
            std::error_code removeEc; std::filesystem::remove(GetNeedleStartBmpFile(p.name), removeEc);
            continue;
        }
        const uint32_t rowBytes=(static_cast<uint32_t>(w)*3u+3u)&~3u;
        const uint32_t imageBytes=rowBytes*static_cast<uint32_t>(h);
        BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
        fh.bfType=0x4D42; fh.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER); fh.bfSize=fh.bfOffBits+imageBytes;
        ih.biSize=sizeof(BITMAPINFOHEADER); ih.biWidth=w; ih.biHeight=h; ih.biPlanes=1; ih.biBitCount=24; ih.biCompression=BI_RGB; ih.biSizeImage=imageBytes;
        const auto path=GetNeedleStartBmpFile(p.name), temp=path.parent_path()/(path.filename().wstring()+L".tmp");
        std::ofstream out(temp,std::ios::binary|std::ios::trunc); if(!out) return false;
        out.write(reinterpret_cast<const char*>(&fh),sizeof(fh)); out.write(reinterpret_cast<const char*>(&ih),sizeof(ih));
        std::vector<unsigned char> row(rowBytes,0);
        for(int y=h-1;y>=0;--y) {
            std::fill(row.begin(),row.end(),0);
            for(int x=0;x<w;++x) { COLORREF c=p.startTemplate[static_cast<size_t>(y)*w+x]; row[x*3]=GetBValue(c); row[x*3+1]=GetGValue(c); row[x*3+2]=GetRValue(c); }
            out.write(reinterpret_cast<const char*>(row.data()),row.size());
        }
        out.flush(); bool ok=static_cast<bool>(out); out.close();
        if(!ok || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) { DeleteFileW(temp.c_str()); return false; }
    }
    return true;
}
static void LoadNeedleStartBitmap(NeedleAreaPreset& p) {
    const auto path=GetNeedleStartBmpFile(p.name);
    std::ifstream in(path,std::ios::binary); if(!in) return;
    BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
    in.read(reinterpret_cast<char*>(&fh),sizeof(fh)); in.read(reinterpret_cast<char*>(&ih),sizeof(ih));
    if(!in || fh.bfType!=0x4D42 || ih.biSize<sizeof(BITMAPINFOHEADER) || ih.biWidth<=0 || ih.biHeight==0 ||
       (ih.biBitCount!=24 && ih.biBitCount!=32) || ih.biCompression!=BI_RGB) return;
    const int w=ih.biWidth,h=std::abs(ih.biHeight); if(w>4000||h>4000||static_cast<uint64_t>(w)*h>4000000ull) return;
    const uint32_t bpp=ih.biBitCount/8,rowBytes=(static_cast<uint32_t>(w)*bpp+3u)&~3u;
    in.seekg(fh.bfOffBits,std::ios::beg); std::vector<COLORREF> pixels(static_cast<size_t>(w)*h); std::vector<unsigned char> row(rowBytes);
    for(int fy=0;fy<h;++fy) { if(!in.read(reinterpret_cast<char*>(row.data()),row.size())) return; int y=ih.biHeight>0?h-1-fy:fy;
        for(int x=0;x<w;++x) { size_t k=static_cast<size_t>(x)*bpp; pixels[static_cast<size_t>(y)*w+x]=RGB(row[k+2],row[k+1],row[k]); } }
    p.startW=w; p.startH=h; p.startTemplate=std::move(pixels);
}
static void SaveNeedleGearConfig() {
    std::error_code ec;
    const auto dir=GetNeedleGearFile().parent_path(); std::filesystem::create_directories(dir,ec); if(ec) return;
    const auto gearPath=GetNeedleGearFile(), areasPath=GetNeedleAreasFile();
    const auto gearTmp=gearPath.parent_path()/(gearPath.filename().wstring()+L".tmp");
    const auto areasTmp=areasPath.parent_path()/(areasPath.filename().wstring()+L".tmp");
    std::ofstream gear(gearTmp,std::ios::binary|std::ios::trunc), areas(areasTmp,std::ios::binary|std::ios::trunc);
    if(!gear||!areas) return;

    std::vector<const NeedleGearPreset*> orderedGear;
    for (const auto& p : g_NeedleGearProfiles) orderedGear.push_back(&p);
    std::sort(orderedGear.begin(), orderedGear.end(), [](const NeedleGearPreset* a, const NeedleGearPreset* b) {
        return CompareClassPresetsW(a->name, b->name);
    });
    for(const auto* p:orderedGear) {
        gear << "Name=" << W2S(p->name) << "\n"
             << "StartDelay=" << p->startDelayMs << "\n"
             << "Gears=" << p->gearCount << "\n";
        for(int i=0;i<10;++i) gear << "T" << i << "=" << p->thresholds[i] << "\n";
        gear << "\n";
    }

    std::vector<const NeedleAreaPreset*> orderedAreas;
    for (const auto& p : g_NeedleAreaProfiles) orderedAreas.push_back(&p);
    std::sort(orderedAreas.begin(), orderedAreas.end(), [](const NeedleAreaPreset* a, const NeedleAreaPreset* b) {
        return CompareClassPresetsW(a->name, b->name);
    });
    for(const auto* p:orderedAreas) {
        areas << "Name=" << W2S(p->name) << "\n"
              << "Duration=" << p->pressDurationMs << "\n";
        areas << "ROI=" << p->roiX << "," << p->roiY << "," << (p->hasROI?1:0) << "\n";
        areas << "Start=" << p->startX << "," << p->startY << "," << p->startW << "," << p->startH << "\n";
        areas << "CalValid=" << (p->calibrationValid?1:0) << "\n";
        if(p->calibrationValid) {
            areas << "CalGeometry=" << p->calibrationCx << "," << p->calibrationCy << "," << p->calibrationRadius << "\n";
            areas << std::setprecision(12) << "CalZero=" << p->calibrationZeroAngle << "\n";
            areas << "CalSweep=" << p->calibrationSweepSpan << "\n";
            areas << "CalDir=" << p->calibrationSweepDir << "\n";
            areas << "CalTicks=";
            for(size_t ti=0;ti<p->calibrationTickAngles.size();++ti) {
                if(ti) areas << ",";
                areas << p->calibrationTickAngles[ti];
            }
            areas << "\n";
        }
        areas << "\n";
    }
    gear.flush(); areas.flush(); bool ok=static_cast<bool>(gear)&&static_cast<bool>(areas); gear.close(); areas.close();
    if(!ok || !MoveFileExW(gearTmp.c_str(),gearPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH) ||
       !MoveFileExW(areasTmp.c_str(),areasPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(gearTmp.c_str()); DeleteFileW(areasTmp.c_str()); return;
    }
    if (SaveNeedleStartBitmaps()) {
        std::error_code legacyEc;
        std::filesystem::remove(GetSharedConfigDirW() / L"NeedleGear.ini", legacyEc);
    }
}
static void LoadNeedleGearConfig() {
    g_NeedleGearProfiles.clear();
    g_NeedleAreaProfiles.clear();

    auto parseGearFile = [&](const std::filesystem::path& path) -> bool {
        std::ifstream in(path, std::ios::binary); if (!in) return false;
        std::string line; NeedleGearPreset* p = nullptr; bool foundPreset = false;
        while (std::getline(in, line)) {
            auto eq = line.find('='); if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            try {
                if (k == "Name") {
                    foundPreset = true;
                    const std::wstring n = NormalizeClassSortString(S2W(v));
                    auto it = std::find_if(g_NeedleGearProfiles.begin(), g_NeedleGearProfiles.end(),
                        [&](const NeedleGearPreset& q) { return q.name == n; });
                    if (it == g_NeedleGearProfiles.end()) {
                        g_NeedleGearProfiles.push_back({});
                        p = &g_NeedleGearProfiles.back();
                        p->name = n;
                    } else p = &*it;
                }
                else if (p && k == "StartDelay") p->startDelayMs = std::clamp(std::stod(v), 0.0, 60000.0);
                else if (p && k == "Gears") p->gearCount = std::clamp(std::stoi(v), 1, 10);
                else if (p && k.size() == 2 && k[0] == 'T' && k[1] >= '0' && k[1] <= '9')
                    p->thresholds[k[1] - '0'] = std::clamp(std::stod(v), 1.0, 20000.0);
            } catch (...) {}
        }
        return foundPreset;
    };

    auto parseAreasFile = [&](const std::filesystem::path& path) -> bool {
        std::ifstream in(path, std::ios::binary); if (!in) return false;
        std::string line; NeedleAreaPreset* p = nullptr; bool foundPreset = false;
        while (std::getline(in, line)) {
            auto eq = line.find('='); if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            try {
                if (k == "Name") {
                    foundPreset = true;
                    const std::wstring n = NormalizeClassSortString(S2W(v));
                    auto it = std::find_if(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
                        [&](const NeedleAreaPreset& q) { return q.name == n; });
                    if (it == g_NeedleAreaProfiles.end()) {
                        g_NeedleAreaProfiles.push_back({});
                        p = &g_NeedleAreaProfiles.back();
                        p->name = n;
                    } else p = &*it;
                }
                else if (p && k == "Duration") p->pressDurationMs = std::clamp(std::stod(v), 1.0, 5000.0);
                else if (p && k == "ROI") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); int has = 0; ss >> p->roiX >> p->roiY >> has; p->hasROI = has != 0; }
                else if (p && k == "Start") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); ss >> p->startX >> p->startY >> p->startW >> p->startH; }
                else if (p && k == "CalValid") p->calibrationValid = (std::stoi(v) != 0);
                else if (p && k == "CalGeometry") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); ss >> p->calibrationCx >> p->calibrationCy >> p->calibrationRadius; }
                else if (p && k == "CalZero") p->calibrationZeroAngle = std::stod(v);
                else if (p && k == "CalSweep") p->calibrationSweepSpan = std::stod(v);
                else if (p && k == "CalDir") p->calibrationSweepDir = std::stoi(v);
                else if (p && k == "CalTicks") { std::istringstream ss(v); std::string item; size_t ti = 0; while (std::getline(ss, item, ',') && ti < p->calibrationTickAngles.size()) p->calibrationTickAngles[ti++] = std::stod(item); if (ti != p->calibrationTickAngles.size()) p->calibrationValid = false; }
            } catch (...) {}
        }
        return foundPreset;
    };

    bool loadedGear = parseGearFile(GetNeedleGearFile());
    bool loadedAreas = parseAreasFile(GetNeedleAreasFile());

    // One-time import from legacy NeedleGear.ini if either split file didn't exist yet
    const auto legacy = GetSharedConfigDirW() / L"NeedleGear.ini";
    if (!loadedGear || !loadedAreas) {
        std::ifstream in(legacy, std::ios::binary);
        if (in) {
            std::string line;
            std::wstring curName;
            double dur = 15.0, delay = 0.0;
            int gears = 5, roiX = 0, roiY = 0, hasRoi = 0, sx = 0, sy = 0, sw = 0, sh = 0, calValid = 0, ccx = 135, ccy = 135, cr = 108, cdir = 1;
            double czero = 0.0, cspan = 0.0;
            std::array<double, 23> cticks{};
            std::array<double, 10> th{{6500,7000,7500,8000,8500,9000,9500,10000,10500,11000}};
            auto flushLegacy = [&]() {
                if (curName.empty()) return;
                if (!loadedGear) {
                    NeedleGearPreset gp;
                    gp.name = curName; gp.startDelayMs = delay; gp.gearCount = gears; gp.thresholds = th;
                    g_NeedleGearProfiles.push_back(std::move(gp));
                }
                if (!loadedAreas) {
                    NeedleAreaPreset ap;
                    ap.name = curName; ap.pressDurationMs = dur; ap.roiX = roiX; ap.roiY = roiY; ap.hasROI = hasRoi != 0;
                    ap.startX = sx; ap.startY = sy; ap.startW = sw; ap.startH = sh;
                    ap.calibrationValid = calValid != 0; ap.calibrationCx = ccx; ap.calibrationCy = ccy; ap.calibrationRadius = cr;
                    ap.calibrationZeroAngle = czero; ap.calibrationSweepSpan = cspan; ap.calibrationSweepDir = cdir; ap.calibrationTickAngles = cticks;
                    g_NeedleAreaProfiles.push_back(std::move(ap));
                }
            };
            while (std::getline(in, line)) {
                auto eq = line.find('='); if (eq == std::string::npos) continue;
                std::string k = line.substr(0, eq), v = line.substr(eq + 1);
                try {
                    if (k == "Name") { flushLegacy(); curName = NormalizeClassSortString(S2W(v)); }
                    else if (k == "Duration") dur = std::clamp(std::stod(v), 1.0, 5000.0);
                    else if (k == "StartDelay") delay = std::clamp(std::stod(v), 0.0, 60000.0);
                    else if (k == "Gears") gears = std::clamp(std::stoi(v), 1, 10);
                    else if (k.size() == 2 && k[0] == 'T' && k[1] >= '0' && k[1] <= '9') th[k[1] - '0'] = std::clamp(std::stod(v), 1.0, 20000.0);
                    else if (k == "ROI") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); ss >> roiX >> roiY >> hasRoi; }
                    else if (k == "Start") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); ss >> sx >> sy >> sw >> sh; }
                    else if (k == "CalValid") calValid = std::stoi(v);
                    else if (k == "CalGeometry") { std::replace(v.begin(), v.end(), ',', ' '); std::istringstream ss(v); ss >> ccx >> ccy >> cr; }
                    else if (k == "CalZero") czero = std::stod(v);
                    else if (k == "CalSweep") cspan = std::stod(v);
                    else if (k == "CalDir") cdir = std::stoi(v);
                    else if (k == "CalTicks") { std::istringstream ss(v); std::string item; size_t ti = 0; while (std::getline(ss, item, ',') && ti < cticks.size()) cticks[ti++] = std::stod(item); }
                } catch (...) {}
            }
            flushLegacy();
        }
    }

    if (g_NeedleGearProfiles.empty()) g_NeedleGearProfiles.push_back({});
    if (g_NeedleAreaProfiles.empty()) g_NeedleAreaProfiles.push_back({});

    for (auto& profile : g_NeedleAreaProfiles) {
        if (profile.calibrationValid) {
            bool valid = profile.calibrationCx >= 0 && profile.calibrationCx < NeedleEngine::ROI_W &&
                profile.calibrationCy >= 0 && profile.calibrationCy < NeedleEngine::ROI_H &&
                profile.calibrationRadius >= 20 && profile.calibrationRadius <= 140 &&
                std::isfinite(profile.calibrationZeroAngle) &&
                std::isfinite(profile.calibrationSweepSpan) &&
                profile.calibrationSweepSpan > 0.0 && profile.calibrationSweepSpan < 360.0 &&
                (profile.calibrationSweepDir == 1 || profile.calibrationSweepDir == -1);
            for (int ti = 1; ti <= 22; ++ti)
                valid = valid && std::isfinite(profile.calibrationTickAngles[ti]) &&
                        profile.calibrationTickAngles[ti] >= 0.0 && profile.calibrationTickAngles[ti] < 360.0;
            if (!valid) profile.calibrationValid = false;
        }
        LoadNeedleStartBitmap(profile);
    }

    for (const auto& kv : ReadGeneralIniSection("Gear")) {
        const std::wstring requested = NormalizeClassSortString(S2W(kv.second));
        if (kv.first == "LastGearNeedlePreset") {
            if (!requested.empty() && std::any_of(g_NeedleGearProfiles.begin(), g_NeedleGearProfiles.end(),
                [&](const NeedleGearPreset& q) { return q.name == requested; })) {
                g_CurrentNeedleGearPresetName = requested;
            }
        } else if (kv.first == "LastAreaNeedlePreset") {
            if (!requested.empty() && std::any_of(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
                [&](const NeedleAreaPreset& q) { return q.name == requested; })) {
                g_CurrentNeedleAreaPresetName = requested;
            }
        }
    }

    if (std::none_of(g_NeedleGearProfiles.begin(), g_NeedleGearProfiles.end(),
        [](const NeedleGearPreset& q) { return q.name == g_CurrentNeedleGearPresetName; }))
        g_CurrentNeedleGearPresetName = g_NeedleGearProfiles.front().name;

    if (std::none_of(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
        [](const NeedleAreaPreset& q) { return q.name == g_CurrentNeedleAreaPresetName; }))
        g_CurrentNeedleAreaPresetName = g_NeedleAreaProfiles.front().name;

    if (!loadedGear || !loadedAreas) SaveNeedleGearConfig();
}

std::atomic<bool> g_AppRunning{ true };
std::atomic<bool> g_MacroRunning{ false };
std::atomic<bool> g_Picking{ false };
std::atomic<bool> g_SnipArmed{ false };
std::atomic<bool> g_Binding{ false };
std::atomic<bool> g_BindingQuickEdit{ false };
std::atomic<bool> g_BindingGearShift{ false };
std::atomic<bool> g_BindingSnip{ false };
std::atomic<bool> g_WaitRelease{ false };

bool g_WindowHidden = false;
bool g_InSettings = false;
bool g_CreatingPreset = false;
bool g_RenamingPreset = false;
bool g_DeletingPreset = false;

bool g_CreatingLamp = false;
bool g_RenamingLamp = false;
bool g_DeletingLamp = false;
bool g_ComboPresetOpen = false;
bool g_ComboLampOpen = false;
bool g_LoadingData = false;
// Suppress EN_CHANGE notifications emitted while the Gear page creates its EDIT controls.
static bool g_InitializingGearControls = false;

int g_TargetX = 0, g_TargetY = 0;
COLORREF g_TargetColor = RGB(0, 0, 0);

int g_StartX = 0, g_StartY = 0, g_StartW = 0, g_StartH = 0;
std::vector<COLORREF> g_StartTemplate;

int g_Hotkey = VK_F5;
int g_QuickEditHotkey = VK_F3;
int g_GearShiftHotkey = 'D';
int g_SnipHotkey = 'Q';
HWND g_PrevForegroundWnd = NULL;
static constexpr double GEAR_FINISH_TIMEOUT_SECONDS = 4.0;

double g_StuckLampTimeoutMs = 80.0;
std::string g_KeyHoldDurationStr = "15";
double g_KeyHoldMinMs = 15.0;
double g_KeyHoldMaxMs = 15.0;

HWND g_HeldArrowWnd = NULL;
int g_HeldArrowId = 0;
int g_HeldRepeatTicks = 0;
HWND g_HoveredBtn = NULL;
HWND g_HoveredComboChevron = NULL;

std::atomic<bool> g_ConfigUpdated{ false };
std::atomic<bool> g_GearConfigWriteAllowed{ true };
HHOOK g_GearKeyboardHook = nullptr;
std::array<bool, 256> g_GearKeyDownState{};
std::array<bool, 256> g_GearSwallowKeyUp{};

LRESULT CALLBACK GearKeyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && lParam) {
        const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (!(key->flags & LLKHF_INJECTED)) {
            const UINT vk = key->vkCode & 0xFF;
            const bool keyUp = (key->flags & LLKHF_UP) != 0;
            if (vk < g_GearKeyDownState.size()) {
                if (keyUp) {
                    g_GearKeyDownState[vk] = false;
                    if (g_GearSwallowKeyUp[vk]) {
                        g_GearSwallowKeyUp[vk] = false;
                        return 1;
                    }
                } else {
                    const bool wasDown = g_GearKeyDownState[vk];
                    g_GearKeyDownState[vk] = true;
                    if (!wasDown) {
                        if (g_Binding || g_BindingQuickEdit || g_BindingGearShift || g_BindingSnip) {
                            if (vk == VK_ESCAPE) {
                                g_Binding = false;
                                g_BindingQuickEdit = false;
                                g_BindingGearShift = false;
                                g_BindingSnip = false;
                                g_WaitRelease = false;
                            } else {
                                g_WaitRelease = false;
                                if (g_Binding) { g_Hotkey = static_cast<int>(vk); g_Binding = false; }
                                else if (g_BindingQuickEdit) { g_QuickEditHotkey = static_cast<int>(vk); g_BindingQuickEdit = false; }
                                else if (g_BindingGearShift) { g_GearShiftHotkey = static_cast<int>(vk); g_BindingGearShift = false; }
                                else if (g_BindingSnip) { g_SnipHotkey = static_cast<int>(vk); g_BindingSnip = false; }
                            }
                            g_GearSwallowKeyUp[vk] = true;
                            if (hMainWnd) {
                                if (vk != VK_ESCAPE) PostMessageW(hMainWnd, GR_WM_BINDING_SAVED, 0, 0);
                                else PostMessageW(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
                            }
                            return 1;
                        }
                        if (!g_Binding && !g_BindingQuickEdit && !g_BindingGearShift && !g_BindingSnip) {
                            if (vk == static_cast<UINT>(g_Hotkey))
                                PostMessageW(hMainWnd, WM_HOTKEY, 1, MAKELPARAM(0, vk));
                            else if (vk == static_cast<UINT>(g_QuickEditHotkey))
                                PostMessageW(hMainWnd, WM_HOTKEY, 3, MAKELPARAM(0, vk));
                            else
                                return CallNextHookEx(g_GearKeyboardHook, nCode, wParam, lParam);
                            return CallNextHookEx(g_GearKeyboardHook, nCode, wParam, lParam);
                        }
                    }
                }
            }
        }
    }
    return CallNextHookEx(g_GearKeyboardHook, nCode, wParam, lParam);
}


std::vector<Preset> g_Presets;
std::wstring g_CurrentPresetName = L"Default";

std::vector<LampProfile> g_LampPresets;
std::wstring g_CurrentLampPresetName = L"Default";

HBRUSH hBgBrush = NULL;
HBRUSH hEditBgBrush = NULL;
HBRUSH hCardBrush = NULL;
HFONT hFont = NULL, hBoldFont = NULL, hSmallFont = NULL, hIconFont = NULL, hHotkeyFont = NULL;

std::filesystem::path GetGearConfigDir() {
    return GetSharedConfigDirW() / L"Gear";
}
std::filesystem::path GetGearConfigFile() { return GetGearConfigDir() / L"GearLampPreset.ini"; }
std::filesystem::path GetGearStartDatFile() { return GetGearConfigDir() / L"GearStart.dat"; }
std::filesystem::path GetGearStartBmFile(const std::wstring& presetName) {
    std::wstring safeName = presetName;
    for (wchar_t& ch : safeName) {
        if (ch < 32 || ch == L'<' || ch == L'>' || ch == L':' || ch == L'"' ||
            ch == L'/' || ch == L'\\' || ch == L'|' || ch == L'?' || ch == L'*')
            ch = L'_';
    }
    while (!safeName.empty() && (safeName.back() == L'.' || safeName.back() == L' '))
        safeName.pop_back();
    if (safeName.empty()) safeName = L"Default";
    if (safeName.size() > 100) safeName.resize(100);
    return GetGearConfigDir() / L"LampStart" / (L"Lamp Start_" + safeName + L".bmp");
}
std::filesystem::path GetLampPresetFile() { return GetGearConfigDir() / L"AreasLampPreset.ini"; }
void EnsureGearConfigFilesMigratedA() {
    const std::filesystem::path dir = GetGearConfigDir();
    if (dir.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto configRoot = GetSharedConfigDirW();
    // Preserve legacy binary start-area data before the old flat layout is retired.
    {
        std::error_code copyEc;
        const auto oldDat = configRoot / L"GearStart.dat";
        const auto newDat = dir / L"GearStart.dat";
        if (std::filesystem::exists(oldDat, copyEc) && !std::filesystem::exists(newDat, copyEc)) {
            copyEc.clear();
            std::filesystem::copy_file(oldDat, newDat, std::filesystem::copy_options::none, copyEc);
        }
    }
    // One-time migration from the previous flat Config layout.
    for (const auto& pair : {
        std::pair<std::filesystem::path,std::filesystem::path>{configRoot / L"GearPreset.ini", dir / L"GearLampPreset.ini"},
        {configRoot / L"LampPreset.ini", dir / L"AreasLampPreset.ini"}
    }) {
        std::error_code moveEc;
        if (std::filesystem::exists(pair.first, moveEc) && !std::filesystem::exists(pair.second, moveEc)) {
            moveEc.clear();
            std::filesystem::copy_file(pair.first, pair.second, std::filesystem::copy_options::none, moveEc);
            if (!moveEc) { std::error_code removeOld; std::filesystem::remove(pair.first, removeOld); }
        }
    }
    const std::filesystem::path startDir = dir / L"LampStart";
    ec.clear();
    std::filesystem::create_directories(startDir, ec);
    ec.clear();
    std::filesystem::create_directories(dir / L"NeedleStart", ec);
    const auto legacyLampStartDir = GetSharedConfigDirW() / L"GearStart";
    ec.clear();
    if (std::filesystem::exists(legacyLampStartDir, ec) && std::filesystem::is_directory(legacyLampStartDir, ec)) {
        for (std::filesystem::directory_iterator it(legacyLampStartDir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            auto name = it->path().filename().wstring();
            if (name.rfind(L"Gear Start_", 0) == 0) name = L"Lamp Start_" + name.substr(11);
            const auto dst = startDir / name;
            std::error_code copyEc;
            if (!std::filesystem::exists(dst, copyEc)) {
                std::filesystem::copy_file(it->path(), dst, std::filesystem::copy_options::none, copyEc);
            } else {
                copyEc.clear();
            }
            if (!copyEc && std::filesystem::exists(dst, copyEc) && !copyEc) {
                std::error_code removeOldFileEc;
                std::filesystem::remove(it->path(), removeOldFileEc);
            }
        }
        // Retire the obsolete standalone GearStart folder only after its files have moved.
        std::error_code removeDirEc;
        std::filesystem::remove(legacyLampStartDir, removeDirEc); // succeeds only when empty
    }

    // Move legacy BMP templates into Config\Gear\LampStart.
    ec.clear();
    if (std::filesystem::exists(dir, ec) && std::filesystem::is_directory(dir, ec)) {
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::wstring oldName = it->path().filename().wstring();
            const std::wstring oldPrefix = L"LampStart_";
            if (oldName.rfind(oldPrefix, 0) != 0) continue;
            const std::wstring ext = it->path().extension().wstring();
            if (_wcsicmp(ext.c_str(), L".bmp") != 0 && _wcsicmp(ext.c_str(), L".bm") != 0) continue;
            const std::wstring newName = L"Lamp Start_" + oldName.substr(oldPrefix.size());
            const auto destination = startDir / newName;
            std::error_code moveEc;
            if (!std::filesystem::exists(destination, moveEc)) {
                moveEc.clear();
                std::filesystem::rename(it->path(), destination, moveEc);
                if (moveEc) {
                    moveEc.clear();
                    std::filesystem::copy_file(it->path(), destination, std::filesystem::copy_options::none, moveEc);
                    if (!moveEc) { std::error_code removeEc; std::filesystem::remove(it->path(), removeEc); }
                }
            }
        }
    }
    // Remove the obsolete standalone hotkey file; StartSnipHotkey now lives in General.ini.
    ec.clear();
    std::filesystem::remove(dir / L"GearHotkeys.ini", ec);

    wchar_t exePath[32768]{};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
    if (!len || len >= std::size(exePath)) return;
    const std::filesystem::path appDir = std::filesystem::path(exePath).parent_path();
    const std::filesystem::path oldDir = appDir / L"config";
    const std::filesystem::path oldIni = oldDir / L"presets.ini";
    const std::filesystem::path oldDat = oldDir / L"start.dat";
    const std::filesystem::path newIni = GetGearConfigFile();
    const std::filesystem::path newDat = GetGearStartDatFile();
    // Migrate filenames from the previous release (with spaces) without changing file contents.
    const std::filesystem::path spacedIni = dir / L"Gear Config.ini";
    const std::filesystem::path spacedDat = dir / L"Gear Config Start .dat";
    const std::filesystem::path previousIni = dir / L"GearConfig.ini";
    const std::filesystem::path previousDat = dir / L"GearConfigStart.dat";
    ec.clear();
    if (!std::filesystem::exists(newIni, ec) && std::filesystem::exists(previousIni, ec)) {
        ec.clear(); std::filesystem::copy_file(previousIni, newIni, std::filesystem::copy_options::none, ec);
    }
    ec.clear();
    if (!std::filesystem::exists(newDat, ec) && std::filesystem::exists(previousDat, ec)) {
        ec.clear(); std::filesystem::copy_file(previousDat, newDat, std::filesystem::copy_options::none, ec);
    }
    ec.clear();
    if (!std::filesystem::exists(newIni, ec) && std::filesystem::exists(spacedIni, ec)) {
        ec.clear();
        std::filesystem::copy_file(spacedIni, newIni, std::filesystem::copy_options::none, ec);
        if (!ec) std::filesystem::remove(spacedIni, ec);
    }
    ec.clear();
    if (!std::filesystem::exists(newDat, ec) && std::filesystem::exists(spacedDat, ec)) {
        ec.clear();
        std::filesystem::copy_file(spacedDat, newDat, std::filesystem::copy_options::none, ec);
        if (!ec) std::filesystem::remove(spacedDat, ec);
    }

    ec.clear();
    if (!std::filesystem::exists(newIni, ec) && std::filesystem::exists(oldIni, ec)) {
        ec.clear();
        std::filesystem::copy_file(oldIni, newIni, std::filesystem::copy_options::none, ec);
        if (!ec) std::filesystem::remove(oldIni, ec);
    }
    ec.clear();
    if (!std::filesystem::exists(newDat, ec) && std::filesystem::exists(oldDat, ec)) {
        ec.clear();
        std::filesystem::copy_file(oldDat, newDat, std::filesystem::copy_options::none, ec);
        if (!ec) std::filesystem::remove(oldDat, ec);
    }
    std::filesystem::remove(oldDir, ec); // succeeds only when the legacy folder is empty
}

WNDPROC g_OldEditProc = nullptr;
WNDPROC g_OldComboProc = nullptr;
WNDPROC g_OldButtonProc = nullptr;

Preset& GetCurrentPreset();
LampProfile& GetCurrentLampPreset();
void SyncUItoData(bool returnFocusToGame = false, bool saveToDisk = true);
void ApplyArrowStep(int ctlId, int ticksHeld);
void StopArrowHold();
void StartSnippingOverlay();

Gdiplus::GraphicsPath* CreateRoundRectPath(float x, float y, float width, float height, float radius) {
    Gdiplus::GraphicsPath* path = new Gdiplus::GraphicsPath();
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

double GetDefaultGearDelay(int gearIndex) {
    switch (gearIndex) {
        case 0: return 0.0001;
        case 1: return 0.0330;
        case 2: return 0.0550;
        case 3: return 0.0770;
        case 4: return 0.0880;
        case 5: return 0.1100;
        case 6: return 0.1320;
        case 7: return 0.1540;
        case 8: return 0.1760;
        case 9: return 0.1980;
        default: return 0.0550 + gearIndex * 0.0220;
    }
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
    return _wcsicmp(a.c_str(), b.c_str()) < 0;
}

LRESULT CALLBACK ButtonSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_MOUSEWHEEL) return SendMessageW(GetParent(hWnd), msg, wParam, lParam);
    int ctlId = (int)GetWindowLongPtr(hWnd, GWLP_ID);
    bool isArrow = (ctlId == GR_ID_START_UP || ctlId == GR_ID_START_DN ||
                   (ctlId >= GR_ID_GEAR_UP_BASE && ctlId < GR_ID_GEAR_UP_BASE + GR_MAX_GEARS) ||
                   (ctlId >= GR_ID_GEAR_DN_BASE && ctlId < GR_ID_GEAR_DN_BASE + GR_MAX_GEARS) ||
                   (ctlId >= GR_ID_NEEDLE_UP_BASE && ctlId < GR_ID_NEEDLE_UP_BASE + 10) ||
                   (ctlId >= GR_ID_NEEDLE_DN_BASE && ctlId < GR_ID_NEEDLE_DN_BASE + 10));

    switch (msg) {
    case WM_ERASEBKGND:
        // Owner-draw buttons paint their entire surface in DrawGdiplusButton.
        // Letting the default handler erase first filled them with the light
        // COLOR_BTNFACE brush for a moment, which showed up as white
        // rectangles on the arrow buttons.
        return 1;
    case WM_MOUSEMOVE: {
        if (g_HoveredBtn != hWnd) {
            HWND prev = g_HoveredBtn;
            g_HoveredBtn = hWnd;
            if (prev && IsWindow(prev)) InvalidateRect(prev, NULL, FALSE);
            InvalidateRect(hWnd, NULL, FALSE);

            TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
        }
        break;
    }
    case WM_MOUSELEAVE: {
        if (g_HoveredBtn == hWnd) {
            g_HoveredBtn = NULL;
            InvalidateRect(hWnd, NULL, FALSE);
        }
        break;
    }
    case WM_LBUTTONDBLCLK: {
        if (isArrow) {
            ApplyArrowStep(ctlId, 0);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        if (isArrow) {
            SetForegroundWindow(hMainWnd);
            SetCapture(hWnd);
            g_HeldArrowWnd = hWnd;
            g_HeldArrowId = ctlId;
            g_HeldRepeatTicks = 0;
            ApplyArrowStep(ctlId, 0);
            SetTimer(hMainWnd, GR_TIMER_ARROW_REPEAT, 250, NULL);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED: {
        if (isArrow && g_HeldArrowWnd == hWnd) {
            StopArrowHold();
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }
    }
    return CallWindowProcW(g_OldButtonProc, hWnd, msg, wParam, lParam);
}

LRESULT CALLBACK ListSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WNDPROC oldProc = (WNDPROC)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    if (msg == WM_MOUSEWHEEL) {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int top = (int)SendMessageW(hWnd, LB_GETTOPINDEX, 0, 0);
        int total = (int)SendMessageW(hWnd, LB_GETCOUNT, 0, 0);

        int step = 2;
        int newTop = (delta > 0) ? (top - step) : (top + step);
        if (newTop < 0) newTop = 0;
        if (newTop >= total) newTop = (total > 0) ? (total - 1) : 0;

        SendMessageW(hWnd, LB_SETTOPINDEX, newTop, 0);
        return 0;
    }
    return CallWindowProcW(oldProc, hWnd, msg, wParam, lParam);
}

LRESULT CALLBACK EditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SETCURSOR) {
        SetCursor(LoadCursor(NULL, IDC_ARROW));
        return TRUE;
    }
    if (msg == WM_MOUSEWHEEL) {
        return SendMessage(GetParent(hWnd), msg, wParam, lParam);
    }
    if (msg == WM_NCPAINT) {
        return 0;
    }
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN) {
            if (hWnd == hEdtNewPreset) {
                if (g_NeedleMode && (g_NeedleCreating || g_NeedleRenaming)) {
                    SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_REN_PRESET, BN_CLICKED), (LPARAM)hBtnRenPreset);
                } else if (g_CreatingPreset || g_RenamingPreset) {
                    SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_REN_PRESET, BN_CLICKED), (LPARAM)hBtnRenPreset);
                }
                return 0;
            }
            if (hWnd == hEdtNewLamp) {
                if (g_CreatingLamp) {
                    SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_REN_LAMP, BN_CLICKED), (LPARAM)hBtnRenLamp);
                } else if (g_RenamingLamp) {
                    SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_REN_LAMP, BN_CLICKED), (LPARAM)hBtnRenLamp);
                }
                return 0;
            }
            SetFocus(hMainWnd);
            SyncUItoData(true, true);
            return 0;
        }
        if (wParam == VK_UP || wParam == VK_DOWN) {
            DWORD selStart = 0;
            SendMessage(hWnd, EM_GETSEL, (WPARAM)&selStart, 0);

            HWND targetWnd = NULL;
            if (hWnd == hEdtStartDelay) {
                if (wParam == VK_DOWN) targetWnd = hGearEdt[0];
            } else {
                int currentIdx = -1;
                for (int i = 0; i < GR_MAX_GEARS; ++i) {
                    if (hGearEdt[i] == hWnd) { currentIdx = i; break; }
                }
                if (currentIdx != -1) {
                    int count = g_NeedleMode ? GetCurrentNeedleGearPreset().gearCount : (int)GetCurrentPreset().gears.size();
                    if (wParam == VK_UP) {
                        targetWnd = (currentIdx == 0) ? hEdtStartDelay : hGearEdt[currentIdx - 1];
                    } else if (wParam == VK_DOWN && currentIdx + 1 < count) {
                        targetWnd = hGearEdt[currentIdx + 1];
                    }
                }
            }
            if (targetWnd) {
                SyncUItoData(false, true);
                SetFocus(targetWnd);
                int len = GetWindowTextLengthA(targetWnd);
                int newPos = (selStart > (DWORD)len) ? len : (int)selStart;
                SendMessage(targetWnd, EM_SETSEL, newPos, newPos);
                return 0;
            }
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            if ((g_NeedleMode && (g_NeedleCreating || g_NeedleRenaming || g_NeedleDeleting)) ||
                (!g_NeedleMode && (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset))) {
                SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_NEW_PRESET, BN_CLICKED), (LPARAM)hBtnNewPreset);
                return 0;
            }
            if (g_CreatingLamp || g_RenamingLamp || g_DeletingLamp) {
                SendMessage(hMainWnd, WM_COMMAND, MAKEWPARAM(GR_ID_BTN_NEW_LAMP, BN_CLICKED), (LPARAM)hBtnNewLamp);
                return 0;
            }
            SetFocus(hMainWnd);
            SyncUItoData(false, true);
            if (g_PrevForegroundWnd && IsWindow(g_PrevForegroundWnd)) {
                SetForegroundWindow(g_PrevForegroundWnd);
            }
            return 0;
        }
    }
    LRESULT res = CallWindowProcA(g_OldEditProc, hWnd, msg, wParam, lParam);
    if (msg == WM_KEYDOWN || msg == WM_CHAR || msg == WM_KEYUP) {
        CURSORINFO ci = { sizeof(CURSORINFO) };
        if (GetCursorInfo(&ci)) {
            if (!(ci.flags & CURSOR_SHOWING)) {
                ShowCursor(TRUE);
            }
        }
        SetCursor(LoadCursor(NULL, IDC_ARROW));
    }
    return res;
}

void DrawCustomComboBox(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

    Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(UG_CLR_CARD), GetGValue(UG_CLR_CARD), GetBValue(UG_CLR_CARD)));
    g.FillRectangle(&bgBrush, 0, 0, w, h);

    const int pillH = std::min(h, UgUi::RowH);
    Gdiplus::GraphicsPath* path = CreateRoundRectPath(0.0f, 0.0f, (float)w, (float)pillH, 7.0f);
    Gdiplus::SolidBrush editBrush(Gdiplus::Color(255, GetRValue(CLR_EDIT_BG), GetGValue(CLR_EDIT_BG), GetBValue(CLR_EDIT_BG)));
    g.FillPath(&editBrush, path);
    delete path;

    int btnWidth = 26;
    bool isChevronHovered = (g_HoveredComboChevron == hWnd);

    int sel = (int)SendMessageW(hWnd, CB_GETCURSEL, 0, 0);
    if (sel != CB_ERR) {
        wchar_t buf[256] = { 0 };
        SendMessageW(hWnd, CB_GETLBTEXT, sel, (LPARAM)buf);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT);
        HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
        RECT textRc = { 10, 0, w - btnWidth - 4, pillH };
        DrawTextW(hdc, buf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
    }

    bool isOpen = UgIsDropdownOpen(hWnd) || ((hWnd == hCmbPreset) ? g_ComboPresetOpen : g_ComboLampOpen);
    const wchar_t* chev = isOpen ? L"\x25B2" : L"\x25BC";
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isChevronHovered ? g_ugTheme.textStrong : CLR_TEXT_MUTED);
    HFONT oldFont = (HFONT)SelectObject(hdc, hSmallFont);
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
        HWND target = inChevron ? hWnd : NULL;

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
            g_HoveredComboChevron = NULL;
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
        DrawCustomComboBox(hWnd, (HDC)wParam);
        return 0;
    }
    }

    LRESULT res = CallWindowProcW(g_OldComboProc, hWnd, msg, wParam, lParam);
    if (msg == WM_KILLFOCUS || msg == WM_SETFOCUS || msg == WM_ENABLE) {
        InvalidateRect(hWnd, NULL, FALSE);
    }
    return res;
}

std::string FormatDouble(double v) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.10g", v);
    std::string s(buf);
    // Trim zeroes only in the fractional part. Trailing zeroes in integer
    // values are significant (7500 RPM must never become 75).
    const size_t exponent = s.find_first_of("eE");
    const size_t decimal = s.find('.');
    if (decimal != std::string::npos && (exponent == std::string::npos || decimal < exponent)) {
        size_t end = exponent == std::string::npos ? s.size() : exponent;
        while (end > decimal + 1 && s[end - 1] == '0') {
            s.erase(end - 1, 1);
            --end;
        }
        if (end == decimal + 1) s.erase(decimal, 1);
    }
    return s;
}

std::string W2S(const std::wstring& w) {
    if (w.empty()) return std::string();
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string res(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &res[0], sz, NULL, NULL);
    return res;
}

std::wstring S2W(const std::string& s) {
    if (s.empty()) return std::wstring();
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring res(sz, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &res[0], sz);
    return res;
}

bool SaveStartTemplateBm() {
    EnsureGearConfigFilesMigratedA();
    std::error_code dirEc;
    std::filesystem::create_directories(GetGearConfigDir() / L"LampStart", dirEc);
    if (dirEc) return false;
    std::vector<const LampProfile*> ordered;
    for (const auto& lp : g_LampPresets) ordered.push_back(&lp);
    std::sort(ordered.begin(), ordered.end(), [](const LampProfile* a, const LampProfile* b) {
        return CompareClassPresetsW(a->name, b->name);
    });
    bool allSaved = true;
    bool wroteAny = false;
    for (const auto* lp : ordered) {
        const int width = lp->startW, height = lp->startH;
        if (lp->startTemplate.empty()) continue;
        if (width <= 0 || height <= 0 ||
            lp->startTemplate.size() < static_cast<size_t>(width) * static_cast<size_t>(height)) {
            allSaved = false;
            continue;
        }
        const uint32_t rowBytes = (static_cast<uint32_t>(width) * 3u + 3u) & ~3u;
        const uint32_t imageBytes = rowBytes * static_cast<uint32_t>(height);
        BITMAPFILEHEADER fh{};
        BITMAPINFOHEADER ih{};
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        fh.bfSize = fh.bfOffBits + imageBytes;
        ih.biSize = sizeof(BITMAPINFOHEADER);
        ih.biWidth = width;
        ih.biHeight = height;
        ih.biPlanes = 1;
        ih.biBitCount = 24;
        ih.biCompression = BI_RGB;
        ih.biSizeImage = imageBytes;
        const auto path = GetGearStartBmFile(lp->name);
        const auto temp = path.parent_path() / (path.filename().wstring() + L".tmp");
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) { allSaved = false; continue; }
        out.write(reinterpret_cast<const char*>(&fh), sizeof(fh));
        out.write(reinterpret_cast<const char*>(&ih), sizeof(ih));
        std::vector<unsigned char> row(rowBytes, 0);
        for (int y = height - 1; y >= 0; --y) {
            std::fill(row.begin(), row.end(), 0);
            for (int x = 0; x < width; ++x) {
                const COLORREF c = lp->startTemplate[static_cast<size_t>(y) * width + x];
                row[static_cast<size_t>(x) * 3 + 0] = GetBValue(c);
                row[static_cast<size_t>(x) * 3 + 1] = GetGValue(c);
                row[static_cast<size_t>(x) * 3 + 2] = GetRValue(c);
            }
            out.write(reinterpret_cast<const char*>(row.data()), row.size());
        }
        out.flush();
        const bool ok = static_cast<bool>(out);
        out.close();
        bool saved = ok;
        if (saved && !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temp.c_str());
            saved = false;
        }
        if (!saved) allSaved = false;
        else {
            wroteAny = true;
            auto legacyPath = path;
            legacyPath.replace_extension(L".bm");
            if (legacyPath != path) { std::error_code removeEc; std::filesystem::remove(legacyPath, removeEc); }
        }
    }
    const bool hasAnyTemplate = std::any_of(g_LampPresets.begin(), g_LampPresets.end(),
        [](const LampProfile& lp) { return !lp.startTemplate.empty(); });
    return allSaved && (wroteAny || !hasAnyTemplate);
}


static bool LoadLegacyStartTemplateBinary() {
    const bool importLegacyCoordinates = !std::filesystem::exists(GetLampPresetFile());
    std::ifstream in(GetGearStartDatFile(),std::ios::binary);if(!in)return false;
    char magic[4]{};if(!in.read(magic,4))return false;const bool v2=std::memcmp(magic,"GSD2",4)==0;uint32_t count=0;
    if(v2){if(!in.read(reinterpret_cast<char*>(&count),4))return false;}else std::memcpy(&count,magic,4);
    if(count>1000)return false;
    for(uint32_t i=0;i<count;++i){uint32_t nameLen=0;if(!in.read(reinterpret_cast<char*>(&nameLen),4)||nameLen>4096)return false;std::string name(nameLen,'\0');if(nameLen&&!in.read(name.data(),nameLen))return false;
        int32_t tx=g_TargetX,ty=g_TargetY,sx=0,sy=0,sw=0,sh=0;uint32_t color=(uint32_t)g_TargetColor;
        if(v2&&(!in.read((char*)&tx,4)||!in.read((char*)&ty,4)||!in.read((char*)&color,4)))return false;
        if(!in.read((char*)&sx,4)||!in.read((char*)&sy,4)||!in.read((char*)&sw,4)||!in.read((char*)&sh,4))return false;
        uint32_t n=0;if(!in.read((char*)&n,4)||n>4000000)return false;std::vector<COLORREF> pixels(n);if(n&&!in.read((char*)pixels.data(),n*sizeof(COLORREF)))return false;
        std::wstring wname=S2W(name);auto it=std::find_if(g_LampPresets.begin(),g_LampPresets.end(),[&](const LampProfile&x){return x.name==wname;});
        if(it==g_LampPresets.end())g_LampPresets.push_back({wname,tx,ty,(COLORREF)color,sx,sy,sw,sh,std::move(pixels)});else { if(importLegacyCoordinates){it->targetX=tx;it->targetY=ty;it->targetColor=(COLORREF)color;it->startX=sx;it->startY=sy;it->startW=sw;it->startH=sh;}it->startTemplate=std::move(pixels); }
    }return true;
}

void LoadLegacyStartTemplateData() {
    const auto path=GetGearStartDatFile();std::ifstream in(path,std::ios::binary);if(!in)return;
    char first[4]{};in.read(first,4);in.close();
    if(std::memcmp(first,"GSD2",4)==0 || (first[0] != ';' && first[0] != '#' && first[0] != 'N')) { LoadLegacyStartTemplateBinary(); return; }
    std::ifstream text(path,std::ios::binary);std::string line;LampProfile* current=nullptr;
    while(std::getline(text,line)){while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();auto trim=[](std::string&v){size_t a=v.find_first_not_of(" \t");if(a==std::string::npos){v.clear();return;}size_t b=v.find_last_not_of(" \t");v=v.substr(a,b-a+1);};trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;size_t eq=line.find('=');if(eq==std::string::npos)continue;std::string key=line.substr(0,eq),val=line.substr(eq+1);trim(key);trim(val);
        if(key=="Name"){std::wstring name=NormalizeClassSortString(S2W(val));auto it=std::find_if(g_LampPresets.begin(),g_LampPresets.end(),[&](const LampProfile&lp){return lp.name==name;});if(it==g_LampPresets.end()){g_LampPresets.push_back({name,g_TargetX,g_TargetY,g_TargetColor,g_StartX,g_StartY,g_StartW,g_StartH,{}});current=&g_LampPresets.back();}else current=&*it;current->startTemplate.clear();}
        else if(current&&key=="Pixels"){std::stringstream ss(val);std::string item;while(std::getline(ss,item,',')){try{current->startTemplate.push_back((COLORREF)std::stoul(item));}catch(...){}}}
    }
}

static void LoadStartTemplateBm() {
    for (auto& lp : g_LampPresets) {
        const auto path = GetGearStartBmFile(lp.name);
        std::ifstream in(path, std::ios::binary);
        std::filesystem::path legacyPath = path;
        legacyPath.replace_extension(L".bm");
        if (!in) {
            in.clear();
            in.open(legacyPath, std::ios::binary);
        }
        if (!in) continue;
        BITMAPFILEHEADER fh{};
        BITMAPINFOHEADER ih{};
        in.read(reinterpret_cast<char*>(&fh), sizeof(fh));
        in.read(reinterpret_cast<char*>(&ih), sizeof(ih));
        if (!in || fh.bfType != 0x4D42 || ih.biSize < sizeof(BITMAPINFOHEADER) ||
            ih.biWidth <= 0 || ih.biHeight == 0 || (ih.biBitCount != 24 && ih.biBitCount != 32) ||
            ih.biCompression != BI_RGB) continue;
        const int width = ih.biWidth;
        const int height = std::abs(ih.biHeight);
        if (width > 4000 || height > 4000 || static_cast<uint64_t>(width) * height > 4000000ull) continue;
        const uint32_t bytesPerPixel = ih.biBitCount / 8;
        const uint32_t rowBytes = (static_cast<uint32_t>(width) * bytesPerPixel + 3u) & ~3u;
        in.seekg(fh.bfOffBits, std::ios::beg);
        std::vector<COLORREF> pixels(static_cast<size_t>(width) * height);
        std::vector<unsigned char> row(rowBytes);
        for (int fileY = 0; fileY < height; ++fileY) {
            if (!in.read(reinterpret_cast<char*>(row.data()), row.size())) { pixels.clear(); break; }
            const int y = ih.biHeight > 0 ? height - 1 - fileY : fileY;
            for (int x = 0; x < width; ++x) {
                const size_t k = static_cast<size_t>(x) * bytesPerPixel;
                pixels[static_cast<size_t>(y) * width + x] = RGB(row[k + 2], row[k + 1], row[k]);
            }
        }
        if (!pixels.empty()) {
            lp.startW = width;
            lp.startH = height;
            lp.startTemplate = std::move(pixels);
        }
    }
}

static bool SaveLampPresetsText() {
    const auto path=GetLampPresetFile(),temp=path.parent_path()/(path.filename().wstring()+L".tmp");
    std::vector<const LampProfile*> ordered;for(const auto&lp:g_LampPresets)ordered.push_back(&lp);std::sort(ordered.begin(),ordered.end(),[](const LampProfile*a,const LampProfile*b){return CompareClassPresetsW(a->name,b->name);});
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out)return false;
    for(const auto*lp:ordered){out<<"Name = "<<W2S(lp->name)<<"\n"<<"LampX = "<<lp->targetX<<"\n"<<"LampY = "<<lp->targetY<<"\n"<<"LampColor = "<<(uint32_t)lp->targetColor<<"\n"<<"StartX = "<<lp->startX<<"\n"<<"StartY = "<<lp->startY<<"\n"<<"StartWidth = "<<lp->startW<<"\n"<<"StartHeight = "<<lp->startH<<"\n\n";}
    out.flush();bool ok=static_cast<bool>(out);out.close();if(ok&&!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());ok=false;}return ok;
}
static void LoadLampPresetsText() {
    std::ifstream in(GetLampPresetFile(),std::ios::binary);if(!in)return;std::string line;LampProfile*cur=nullptr;
    while(std::getline(in,line)){while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();auto trim=[](std::string&v){size_t a=v.find_first_not_of(" \t");if(a==std::string::npos){v.clear();return;}size_t b=v.find_last_not_of(" \t");v=v.substr(a,b-a+1);};trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;size_t eq=line.find('=');if(eq==std::string::npos)continue;std::string key=line.substr(0,eq),val=line.substr(eq+1);trim(key);trim(val);
        if(key=="Name"){std::wstring name=NormalizeClassSortString(S2W(val));auto it=std::find_if(g_LampPresets.begin(),g_LampPresets.end(),[&](const LampProfile&lp){return lp.name==name;});if(it==g_LampPresets.end()){g_LampPresets.push_back({name,0,0,RGB(0,0,0),0,0,0,0,{}});cur=&g_LampPresets.back();}else cur=&*it;}
        else if(cur){try{if(key=="LampX")cur->targetX=std::stoi(val);else if(key=="LampY")cur->targetY=std::stoi(val);else if(key=="LampColor")cur->targetColor=(COLORREF)std::stoul(val);else if(key=="StartX")cur->startX=std::stoi(val);else if(key=="StartY")cur->startY=std::stoi(val);else if(key=="StartWidth")cur->startW=std::stoi(val);else if(key=="StartHeight")cur->startH=std::stoi(val);}catch(...){}}
    }
}

static bool TryParseKeyHoldDuration(const std::string& raw, double& minMs, double& maxMs);

// Always capture the live edit-control contents before any Gear save. Several
// unrelated Gear actions call SaveConfig(), so relying only on EN_CHANGE or
// focus-loss messages allowed stale globals to overwrite the timing values.
static void CaptureGearTimingControls() {
    if (hEdtKeyHold && IsWindow(hEdtKeyHold)) {
        char value[128]{};
        GetWindowTextA(hEdtKeyHold, value, static_cast<int>(sizeof(value)));
        double minMs = 0.0, maxMs = 0.0;
        if (TryParseKeyHoldDuration(value, minMs, maxMs)) {
            g_KeyHoldDurationStr = value;
            g_KeyHoldMinMs = minMs;
            g_KeyHoldMaxMs = maxMs;
        }
    }
    // Stuck Lamp Wait is only editable in Lamp mode. In Needle mode retain
    // the last committed global value instead of reading its hidden control.
    if (!g_NeedleMode && hEdtStuckTimeout && IsWindow(hEdtStuckTimeout)) {
        char value[128]{};
        GetWindowTextA(hEdtStuckTimeout, value, static_cast<int>(sizeof(value)));
        char* end = nullptr;
        const double parsed = std::strtod(value, &end);
        if (end != value && *end == '\0' && std::isfinite(parsed) && parsed >= 0.0 && parsed <= 60000.0)
            g_StuckLampTimeoutMs = parsed;
    }
}

bool SaveConfig() {
    if(g_LoadingData)return true;
    CaptureGearTimingControls();
    EnsureGearConfigFilesMigratedA();
    for(auto&p:g_Presets)p.name=NormalizeClassSortString(p.name);
    for(auto&p:g_LampPresets)p.name=NormalizeClassSortString(p.name);
    g_CurrentPresetName=NormalizeClassSortString(g_CurrentPresetName);
    g_CurrentLampPresetName=NormalizeClassSortString(g_CurrentLampPresetName);
    std::sort(g_Presets.begin(),g_Presets.end(),[](const Preset&a,const Preset&b){return CompareClassPresetsW(a.name,b.name);});
    std::sort(g_LampPresets.begin(),g_LampPresets.end(),[](const LampProfile&a,const LampProfile&b){return CompareClassPresetsW(a.name,b.name);});
    std::ostringstream ss;for(const auto&p:g_Presets){ss<<"Name = "<<W2S(p.name)<<"\n"<<"StartDelay = "<<FormatDouble(p.startDelayMs)<<"\n"<<"Gears = "<<p.gears.size()<<"\n";for(size_t i=0;i<p.gears.size();++i)ss<<"G"<<(i+1)<<" = "<<FormatDouble(p.gears[i].delay)<<"\n";ss<<"\n";}
    bool presetSaved = false;
    if (g_GearConfigWriteAllowed.load(std::memory_order_acquire)) {
        const auto gearPath=GetGearConfigFile(),temp=gearPath.parent_path()/(gearPath.filename().wstring()+L".tmp");
        std::ofstream file(temp,std::ios::binary|std::ios::trunc);
        presetSaved=file.is_open();
        if(presetSaved){file<<ss.str();file.flush();presetSaved=static_cast<bool>(file);}
        if(file.is_open()){file.close();if(file.fail())presetSaved=false;}
        if(presetSaved&&!MoveFileExW(temp.c_str(),gearPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());presetSaved=false;}
        if(!presetSaved) DeleteFileW(temp.c_str());
    }
    const bool lampSaved=SaveLampPresetsText();
    const bool generalSaved=WriteGeneralIniSection("Gear",{{"RunStopHotkey",std::to_string(g_Hotkey)},{"QuikEditHotkey",std::to_string(g_QuickEditHotkey)},{"GearShiftHotkey",std::to_string(g_GearShiftHotkey)},{"StartSnipHotkey",std::to_string(g_SnipHotkey)},{"LastAreaLampPreset",W2S(g_CurrentLampPresetName)},{"LastGearLampPreset",W2S(g_CurrentPresetName)},{"LastAreaNeedlePreset",W2S(g_CurrentNeedleAreaPresetName)},{"LastGearNeedlePreset",W2S(g_CurrentNeedleGearPresetName)},{"LastGearMode",g_NeedleMode?"Needle":"Lamp"},{"ClickDuration",g_KeyHoldDurationStr},{"StuckLampWait",FormatDouble(g_StuckLampTimeoutMs)}});
    const bool startImagesSaved = SaveStartTemplateBm();
    const bool saveOk = presetSaved && lampSaved && generalSaved && startImagesSaved;
    if (saveOk) {
        std::error_code ec;
        auto dir = GetGearConfigDir();
        std::filesystem::remove(dir / L"GearConfig.ini", ec);
        std::filesystem::remove(dir / L"GearConfigStart.dat", ec);
        std::filesystem::remove(dir / L"Gear Config.ini", ec);
        std::filesystem::remove(dir / L"Gear Config Start .dat", ec);
        std::filesystem::remove(GetGearStartDatFile(), ec);
    }
    g_ConfigUpdated.store(saveOk, std::memory_order_release);
    return saveOk;
}

static bool TryParseKeyHoldDuration(const std::string& raw, double& minMs, double& maxMs) {
    auto trim = [](std::string v) {
        const size_t first = v.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return std::string{};
        const size_t last = v.find_last_not_of(" \t\r\n");
        return v.substr(first, last - first + 1);
    };
    const std::string s = trim(raw);
    if (s.empty()) return false;
    const size_t dash = s.find('-');
    auto parseOne = [&](const std::string& part, double& value) {
        const std::string token = trim(part);
        if (token.empty()) return false;
        char* end = nullptr;
        value = std::strtod(token.c_str(), &end);
        return end != token.c_str() && *end == '\0' && std::isfinite(value) &&
               value >= 1.0 && value <= 5000.0;
    };
    if (dash == std::string::npos) {
        if (!parseOne(s, minMs)) return false;
        maxMs = minMs; // A single value is always deterministic, never randomized.
        return true;
    }
    if (s.find('-', dash + 1) != std::string::npos) return false;
    if (!parseOne(s.substr(0, dash), minMs) || !parseOne(s.substr(dash + 1), maxMs))
        return false;
    if (maxMs < minMs) std::swap(minMs, maxMs);
    return true;
}

void ParseKeyHoldDuration() {
    double minMs = 15.0, maxMs = 15.0;
    if (!TryParseKeyHoldDuration(g_KeyHoldDurationStr, minMs, maxMs)) {
        g_KeyHoldDurationStr = "15";
        g_KeyHoldMinMs = 15.0;
        g_KeyHoldMaxMs = 15.0;
        return;
    }
    g_KeyHoldMinMs = minMs;
    g_KeyHoldMaxMs = maxMs;
}

// Persist timing values independently, then verify the exact values read back
// from General.ini. The profile-API fallback handles an INI that the stream
// writer cannot replace (for example, transient file-sharing/locking issues).
static bool SaveGearTimingSettings() {
    CaptureGearTimingControls();
    const std::string clickValue = g_KeyHoldDurationStr;
    const std::string stuckValue = FormatDouble(g_StuckLampTimeoutMs);

    bool saved = WriteGeneralIniSection("Gear", {
        {"ClickDuration", clickValue},
        {"StuckLampWait", stuckValue}
    });

    auto verify = [&]() {
        std::string clickRead, stuckRead;
        for (const auto& kv : ReadGeneralIniSection("Gear")) {
            std::string key;
            for (unsigned char c : kv.first)
                if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
            if (key == "clickduration" || key == "clickdurationms" || key == "keyholdduration") clickRead = kv.second;
            else if (key == "stucklampwait" || key == "stucklampwaitms" || key == "stucklamptimeoutms") stuckRead = kv.second;
        }
        return clickRead == clickValue && stuckRead == stuckValue;
    };

    if (!saved || !verify()) {
        const auto iniPath = GetGeneralIniPath();
        if (!iniPath.empty()) {
            const std::wstring clickWide(clickValue.begin(), clickValue.end());
            const std::wstring stuckWide(stuckValue.begin(), stuckValue.end());
            const bool clickOk = WritePrivateProfileStringW(L"Gear", L"ClickDuration", clickWide.c_str(), iniPath.c_str()) != FALSE;
            const bool stuckOk = WritePrivateProfileStringW(L"Gear", L"StuckLampWait", stuckWide.c_str(), iniPath.c_str()) != FALSE;
            WritePrivateProfileStringW(nullptr, nullptr, nullptr, iniPath.c_str()); // flush profile cache
            saved = clickOk && stuckOk && verify();
            // Run the canonical section writer once more so key order remains
            // ClickDuration followed by StuckLampWait in General.ini.
            if (saved) {
                WriteGeneralIniSection("Gear", {
                    {"ClickDuration", clickValue},
                    {"StuckLampWait", stuckValue}
                });
            }
        }
    }
    return saved && verify();
}

void LoadConfig() {
    g_LoadingData=true;EnsureGearConfigFilesMigratedA();g_Presets.clear();g_LampPresets.clear();
    std::error_code gearExistsEc;
    const bool gearConfigExisted = std::filesystem::exists(GetGearConfigFile(), gearExistsEc) && !gearExistsEc;
    size_t gearNameLines = 0;
    bool gearLegacyPresetMarker = false;
    if (gearConfigExisted) {
        std::ifstream verifyGear(GetGearConfigFile(), std::ios::binary);
        std::string verifyLine;
        if (!verifyGear.is_open()) gearExistsEc = std::make_error_code(std::errc::permission_denied);
        else while (std::getline(verifyGear, verifyLine)) {
            auto first = verifyLine.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) continue;
            std::string v = verifyLine.substr(first);
            if (v.rfind("Name =", 0) == 0) ++gearNameLines;
            if (v.rfind("[Preset", 0) == 0) gearLegacyPresetMarker = true;
        }
        if (verifyGear.bad()) gearExistsEc = std::make_error_code(std::errc::io_error);
    }
    g_GearConfigWriteAllowed.store(!gearConfigExisted && !gearExistsEc, std::memory_order_release);
    g_SnipHotkey = 'Q';
    auto trim=[](std::string&v){size_t a=v.find_first_not_of(" \t\r\n");if(a==std::string::npos){v.clear();return;}size_t b=v.find_last_not_of(" \t\r\n");v=v.substr(a,b-a+1);};
    {std::ifstream in(GetGearConfigFile(),std::ios::binary);std::string line;Preset*cur=nullptr;LampProfile* oldLamp=nullptr;while(std::getline(in,line)){trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;if(line.front()=='['&&line.back()==']'){std::string sec=line.substr(1,line.size()-2);cur=nullptr;oldLamp=nullptr;if(sec=="Preset") { g_Presets.push_back(Preset{}); cur=&g_Presets.back(); } else if(sec.rfind("Preset_",0)==0 && sec!="PresetNames") { g_Presets.push_back(Preset{}); cur=&g_Presets.back(); cur->name=NormalizeClassSortString(S2W(sec.substr(7))); } else if(sec.rfind("LampPreset_",0)==0) { g_LampPresets.push_back({NormalizeClassSortString(S2W(sec.substr(11))),0,0,RGB(0,0,0),0,0,0,0,{}}); oldLamp=&g_LampPresets.back(); } continue;}size_t eq=line.find('=');if(eq==std::string::npos)continue;std::string key=line.substr(0,eq),val=line.substr(eq+1);trim(key);trim(val);if(key=="Name"){std::wstring name=NormalizeClassSortString(S2W(val));if(!cur || (!cur->name.empty() && cur->name!=name)){g_Presets.push_back(Preset{});cur=&g_Presets.back();}cur->name=name;oldLamp=nullptr;continue;}if(oldLamp){try{if(key=="TargetX")oldLamp->targetX=std::stoi(val);else if(key=="TargetY")oldLamp->targetY=std::stoi(val);else if(key=="TargetColor")oldLamp->targetColor=(COLORREF)std::stoul(val);else if(key=="StartX")oldLamp->startX=std::stoi(val);else if(key=="StartY")oldLamp->startY=std::stoi(val);else if(key=="StartW")oldLamp->startW=std::stoi(val);else if(key=="StartH")oldLamp->startH=std::stoi(val);}catch(...){}continue;}if(!cur)continue;try{if(key=="StartDelay"||key=="Start Delay Ms"||key=="StartDelayMs")cur->startDelayMs=std::stod(val);else if(key=="Gears"){size_t n=std::min<size_t>(GR_MAX_GEARS,std::stoul(val));cur->gears.resize(n);}else if(key.size()>1&&key[0]=='G'){size_t idx=std::stoul(key.substr(1));if(idx>=1&&idx<=GR_MAX_GEARS){if(cur->gears.size()<idx)cur->gears.resize(idx);cur->gears[idx-1].delay=std::stod(val);}}else if(key.find("_D")!=std::string::npos){size_t idx=std::stoul(key.substr(1,key.find('_')-1));if(idx<GR_MAX_GEARS){if(cur->gears.size()<=idx)cur->gears.resize(idx+1);cur->gears[idx].delay=std::stod(val);}}}catch(...){}}}
    LoadLampPresetsText();
    // Read legacy inline lamp profiles and old coordinate values only when new files are absent.
    if(g_LampPresets.empty()){
        std::ifstream old(GetGearConfigFile(),std::ios::binary);std::string line,section;LampProfile*lp=nullptr;
        while(std::getline(old,line)){trim(line);if(line.empty())continue;if(line.front()=='['&&line.back()==']'){section=line.substr(1,line.size()-2);if(section.rfind("LampPreset_",0)==0){g_LampPresets.push_back({S2W(section.substr(11)),0,0,RGB(0,0,0),0,0,0,0,{}});lp=&g_LampPresets.back();}else lp=nullptr;continue;}size_t eq=line.find('=');if(eq==std::string::npos||!lp)continue;std::string k=line.substr(0,eq),v=line.substr(eq+1);trim(k);trim(v);try{if(k=="TargetX")lp->targetX=std::stoi(v);else if(k=="TargetY")lp->targetY=std::stoi(v);else if(k=="TargetColor")lp->targetColor=(COLORREF)std::stoul(v);else if(k=="StartX")lp->startX=std::stoi(v);else if(k=="StartY")lp->startY=std::stoi(v);else if(k=="StartW")lp->startW=std::stoi(v);else if(k=="StartH")lp->startH=std::stoi(v);}catch(...){}}
    }
    const bool hasLampPresetFile=std::filesystem::exists(GetLampPresetFile());
    for (const auto& kv : ReadGeneralIniSection("Gear")) {
        try {
            std::string key;
            key.reserve(kv.first.size());
            for (unsigned char c : kv.first)
                if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));

            if (!hasLampPresetFile && key == "targetx") g_TargetX = std::stoi(kv.second);
            else if (!hasLampPresetFile && key == "targety") g_TargetY = std::stoi(kv.second);
            else if (!hasLampPresetFile && key == "targetcolor") g_TargetColor = (COLORREF)std::stoul(kv.second);
            else if (!hasLampPresetFile && key == "startx") g_StartX = std::stoi(kv.second);
            else if (!hasLampPresetFile && key == "starty") g_StartY = std::stoi(kv.second);
            else if (!hasLampPresetFile && key == "startw") g_StartW = std::stoi(kv.second);
            else if (!hasLampPresetFile && key == "starth") g_StartH = std::stoi(kv.second);
            else if (key == "runstophotkey" || key == "hotkey") g_Hotkey = std::stoi(kv.second);
            else if (key == "quikedithotkey" || key == "quickedithotkey") g_QuickEditHotkey = std::stoi(kv.second);
            else if (key == "gearshifthotkey") { int vk = std::stoi(kv.second); if (vk > 0 && vk <= 255) g_GearShiftHotkey = vk; }
            else if (key == "startsniphotkey") { int vk = std::stoi(kv.second); if (vk > 0 && vk <= 255) g_SnipHotkey = vk; }
            else if (key == "stucklampwait" || key == "stucklampwaitms" || key == "stucklamptimeoutms") {
                const double value = std::stod(kv.second);
                if (std::isfinite(value) && value >= 0.0 && value <= 60000.0) g_StuckLampTimeoutMs = value;
            }
            else if (key == "clickduration" || key == "clickdurationms" || key == "keyholdduration") {
                double minMs = 0.0, maxMs = 0.0;
                if (TryParseKeyHoldDuration(kv.second, minMs, maxMs)) g_KeyHoldDurationStr = kv.second;
            }
            else if (key == "lastgearlamppreset" || key == "lastgearpreset" || key == "lastpreset") g_CurrentPresetName = NormalizeClassSortString(S2W(kv.second));
            else if (key == "lastarealamppreset" || key == "lastlamppreset") g_CurrentLampPresetName = NormalizeClassSortString(S2W(kv.second));
            else if (key == "lastgearmode") g_NeedleMode = (kv.second == "Needle" || kv.second == "needle" || kv.second == "1");
        } catch (...) {}
    }
    ParseKeyHoldDuration();
    // Validate the parsed values themselves, not the number of Name lines.
    // The old count-based check could reject a perfectly readable preset file
    // (for example after a legacy migration), leaving autosave disabled for
    // the entire session. In that state edits looked successful but were
    // silently discarded and defaults returned on the next launch.
    const bool parsedGearPresetsHaveValues = !g_Presets.empty() &&
        std::all_of(g_Presets.begin(), g_Presets.end(), [](const Preset& p) {
            // Zero is a valid immediate gear delay. Do not disable all future
            // saves merely because a preset intentionally has only zero delays.
            return !p.name.empty() && !p.gears.empty() &&
                std::all_of(p.gears.begin(), p.gears.end(), [](const Gear& g) {
                    return std::isfinite(g.delay) && g.delay >= 0.0 && g.delay <= 60000.0;
                });
        });
    const bool gearModernConfigValid = parsedGearPresetsHaveValues;
    const bool gearLegacyConfigValid = gearNameLines == 0 && gearLegacyPresetMarker && parsedGearPresetsHaveValues;
    if (gearConfigExisted && !gearExistsEc && (gearModernConfigValid || gearLegacyConfigValid))
        g_GearConfigWriteAllowed.store(true, std::memory_order_release);
    if(g_Presets.empty()){g_Presets.push_back({L"Default",0.0,{{0.0001},{0.0330},{0.0550}}});g_CurrentPresetName=L"Default";}
    if(g_LampPresets.empty())g_LampPresets.push_back({L"Default",g_TargetX,g_TargetY,g_TargetColor,g_StartX,g_StartY,g_StartW,g_StartH,{}});
    for(auto&p:g_Presets)p.name=NormalizeClassSortString(p.name);for(auto&p:g_LampPresets)p.name=NormalizeClassSortString(p.name);
    std::sort(g_Presets.begin(),g_Presets.end(),[](const Preset&a,const Preset&b){return CompareClassPresetsW(a.name,b.name);});std::sort(g_LampPresets.begin(),g_LampPresets.end(),[](const LampProfile&a,const LampProfile&b){return CompareClassPresetsW(a.name,b.name);});
    LoadLegacyStartTemplateData(); LoadStartTemplateBm();
    if (SaveStartTemplateBm()) { std::error_code legacyDatEc; std::filesystem::remove(GetGearStartDatFile(), legacyDatEc); }
    if(std::none_of(g_Presets.begin(),g_Presets.end(),[&](const Preset&p){return p.name==g_CurrentPresetName;}))g_CurrentPresetName=g_Presets.front().name;
    if(std::none_of(g_LampPresets.begin(),g_LampPresets.end(),[&](const LampProfile&p){return p.name==g_CurrentLampPresetName;}))g_CurrentLampPresetName=g_LampPresets.front().name;
    for(auto&lp:g_LampPresets)if(lp.name==g_CurrentLampPresetName){g_TargetX=lp.targetX;g_TargetY=lp.targetY;g_TargetColor=lp.targetColor;g_StartX=lp.startX;g_StartY=lp.startY;g_StartW=lp.startW;g_StartH=lp.startH;g_StartTemplate=lp.startTemplate;break;}
    g_LoadingData=false;
}

Preset& GetCurrentPreset() {
    for (auto& p : g_Presets) {
        if (p.name == g_CurrentPresetName) return p;
    }
    return g_Presets[0];
}

LampProfile& GetCurrentLampPreset() {
    for (auto& p : g_LampPresets) {
        if (p.name == g_CurrentLampPresetName) return p;
    }
    return g_LampPresets[0];
}

std::string GetKeyName(UINT vk) {
    UINT scanCode = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    switch (vk) {
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        case VK_RCONTROL: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        case VK_APPS: case VK_PRIOR: case VK_NEXT: case VK_END:
        case VK_HOME: case VK_INSERT: case VK_DELETE: case VK_DIVIDE:
        case VK_NUMLOCK: scanCode |= KF_EXTENDED; break;
    }
    char name[64] = { 0 };
    if (GetKeyNameTextA(scanCode << 16, name, 64) == 0) {
        return "VK:" + std::to_string(vk);
    }
    return std::string(name);
}

static inline bool ColorMatches(COLORREF a, COLORREF b, int tol = 22) {
    const int dr = (int)GetRValue(a) - (int)GetRValue(b);
    const int dg = (int)GetGValue(a) - (int)GetGValue(b);
    const int db = (int)GetBValue(a) - (int)GetBValue(b);
    return std::abs(dr) <= tol && std::abs(dg) <= tol && std::abs(db) <= tol;
}

static inline LONGLONG SecondsToQpc(double seconds, LONGLONG freq) {
    if (seconds <= 0.0) return 0;
    const long double ticks = (long double)seconds * (long double)freq;
    if (ticks <= 0.0L) return 0;
    if (ticks >= (long double)(std::numeric_limits<LONGLONG>::max)())
        return (std::numeric_limits<LONGLONG>::max)();
    return (LONGLONG)std::llround(ticks);
}

static inline LONGLONG QpcNow() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

static inline COLORREF ReadPixel(HDC screen, HDC mem, int x, int y) {
    BitBlt(mem, 0, 0, 1, 1, screen, x, y, SRCCOPY);
    return GetPixel(mem, 0, 0);
}

static inline bool TargetOn(COLORREF c, COLORREF target) {
    return ColorMatches(c, target, 18);
}

static bool MatchStartTemplate(HDC hScreen, HDC hTplDC, int sx, int sy, int sw, int sh, const std::vector<COLORREF>& tpl) {
    if (sw <= 0 || sh <= 0 || tpl.empty() || (size_t)(sw * sh) != tpl.size()) return false;

    BitBlt(hTplDC, 0, 0, sw, sh, hScreen, sx, sy, SRCCOPY);

    int totalSamples = 0;
    int matchedSamples = 0;

    int step = 1;
    if (sw * sh > 2500) step = 3;
    else if (sw * sh > 600) step = 2;

    for (int y = 0; y < sh; y += step) {
        for (int x = 0; x < sw; x += step) {
            COLORREF cur = GetPixel(hTplDC, x, y);
            COLORREF expected = tpl[y * sw + x];
            if (ColorMatches(cur, expected, 26)) {
                matchedSamples++;
            }
            totalSamples++;
        }
    }

    if (totalSamples == 0) return false;
    double ratio = (double)matchedSamples / (double)totalSamples;
    return ratio >= 0.85;
}

static LONGLONG g_PendingKeyUpQpc = 0;
static INPUT g_PendingKeyUpInput = {};

static inline void ProcessPendingKeyUp(LONGLONG now) {
    if (g_PendingKeyUpQpc > 0 && now >= g_PendingKeyUpQpc) {
        SendInput(1, &g_PendingKeyUpInput, sizeof(INPUT));
        g_PendingKeyUpQpc = 0;
    }
}

static inline void WaitUntilQpc(LONGLONG target) {
    while (true) {
        const LONGLONG now = QpcNow();
        if (now >= target) return;
        ProcessPendingKeyUp(now);
        _mm_pause();
    }
}

static inline void SendKeyAtQpc(LONGLONG sendDownTarget, LONGLONG holdTicks, INPUT& down, INPUT& up) {
    if (g_PendingKeyUpQpc > 0 && sendDownTarget <= g_PendingKeyUpQpc) {
        SendInput(1, &g_PendingKeyUpInput, sizeof(INPUT));
        g_PendingKeyUpQpc = 0;
    }
    WaitUntilQpc(sendDownTarget);
    SendInput(1, &down, sizeof(INPUT));
    g_PendingKeyUpQpc = sendDownTarget + holdTicks;
    g_PendingKeyUpInput = up;
}

static inline int BuildRunDelays(const Preset& preset, LONGLONG freq, LONGLONG (&out)[GR_MAX_GEARS]) {
    const int count = (std::min)((int)preset.gears.size(), GR_MAX_GEARS);
    for (int i = 0; i < count; ++i)
        out[i] = SecondsToQpc(preset.gears[i].delay, freq);
    return count;
}

enum MacroRaceState {
    RACE_STATE_WAIT_START,
    RACE_STATE_RACING,
    RACE_STATE_FINISHED
};

void MacroThread() {
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    const LONGLONG qpcFreq = freq.QuadPart;
    timeBeginPeriod(1);

    HANDLE currentThread = GetCurrentThread();
    // High priority without pinning Gear to a potentially busy CPU core.
    SetThreadPriority(currentThread, THREAD_PRIORITY_HIGHEST);
    SetThreadPriorityBoost(currentThread, TRUE);

    INPUT keyDown = {};
    keyDown.type = INPUT_KEYBOARD;
    const UINT gearScanCode = MapVirtualKeyW(static_cast<UINT>(g_GearShiftHotkey), MAPVK_VK_TO_VSC_EX);
    const DWORD gearKeyFlags = gearScanCode
        ? (KEYEVENTF_SCANCODE | (HIBYTE(gearScanCode) ? KEYEVENTF_EXTENDEDKEY : 0)) : 0;
    keyDown.ki.wVk = gearScanCode ? 0 : static_cast<WORD>(g_GearShiftHotkey);
    keyDown.ki.wScan = gearScanCode ? LOBYTE(gearScanCode) : 0;
    keyDown.ki.dwFlags = gearKeyFlags;
    keyDown.ki.dwExtraInfo = WarmUpModule::app::kGearInputTag;

    INPUT keyUp = {};
    keyUp.type = INPUT_KEYBOARD;
    keyUp.ki.wVk = gearScanCode ? 0 : static_cast<WORD>(g_GearShiftHotkey);
    keyUp.ki.wScan = gearScanCode ? LOBYTE(gearScanCode) : 0;
    keyUp.ki.dwFlags = gearKeyFlags | KEYEVENTF_KEYUP;
    keyUp.ki.dwExtraInfo = WarmUpModule::app::kGearInputTag;

    HDC hScreen = GetDC(NULL);
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, 1, 1);
    HGDIOBJ oldBmp = SelectObject(hMem, hBmp);

    HDC hTplDC = CreateCompatibleDC(hScreen);
    HBITMAP hTplBmp = CreateCompatibleBitmap(hScreen, 800, 600);
    HGDIOBJ oldTplBmp = SelectObject(hTplDC, hTplBmp);

    bool wasRunning = false;
    bool timingFallback = false;     // Once Stuck Lamp Wait expires, stay on gear-to-gear timing.
    LONGLONG previousShiftDownQpc = 0;
    LONGLONG lastOnQpc = QpcNow();
    LONGLONG raceStartQpc = lastOnQpc;
    LONGLONG raceFinishQpc = lastOnQpc;
    LONGLONG stuckTimeoutTicks = SecondsToQpc(g_StuckLampTimeoutMs / 1000.0, qpcFreq);
    LONGLONG finishTimeoutTicks = SecondsToQpc(GEAR_FINISH_TIMEOUT_SECONDS, qpcFreq);
    LONGLONG startDelayTicks = 0;

    int runTargetX = g_TargetX, runTargetY = g_TargetY;
    COLORREF runTargetColor = g_TargetColor;

    int runStartX = g_StartX, runStartY = g_StartY, runStartW = g_StartW, runStartH = g_StartH;
    std::vector<COLORREF> runStartTpl = g_StartTemplate;

    LONGLONG gearDelayTicks[GR_MAX_GEARS] = {};
    int gearCount = 0;
    int currentGearIndex = 0;
    MacroRaceState raceState = RACE_STATE_WAIT_START;

    auto ReloadConfig = [&]() {
        Preset& preset = GetCurrentPreset();
        gearCount = BuildRunDelays(preset, qpcFreq, gearDelayTicks);
        startDelayTicks = SecondsToQpc(preset.startDelayMs / 1000.0, qpcFreq);
        stuckTimeoutTicks = SecondsToQpc(g_StuckLampTimeoutMs / 1000.0, qpcFreq);
        finishTimeoutTicks = SecondsToQpc(GEAR_FINISH_TIMEOUT_SECONDS, qpcFreq);
        runTargetX = g_TargetX; runTargetY = g_TargetY; runTargetColor = g_TargetColor;
        runStartX = g_StartX; runStartY = g_StartY; runStartW = g_StartW; runStartH = g_StartH;
        runStartTpl = g_StartTemplate;
    };

    while (g_AppRunning) {
        const bool running = g_MacroRunning.load(std::memory_order_relaxed);
        const LONGLONG loopNow = QpcNow();
        ProcessPendingKeyUp(loopNow);

        if (g_ConfigUpdated.exchange(false, std::memory_order_acq_rel)) {
            ReloadConfig();
        }

        if (running && !wasRunning) {
            ReloadConfig();
            currentGearIndex = 0;
            g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
            timingFallback = false;
            previousShiftDownQpc = 0;
            raceState = (runStartW > 0 && runStartH > 0 && !runStartTpl.empty()) ? RACE_STATE_WAIT_START : RACE_STATE_RACING;
            raceStartQpc = loopNow;
            lastOnQpc = loopNow;

            int newSt = (raceState == RACE_STATE_WAIT_START) ? STATUS_WAITING_START : STATUS_RUNNING;
            if (g_CurrentStatus.exchange(newSt) != newSt) {
                PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
            }
        }
        wasRunning = running;

        if (g_Picking) {
            bool lDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (g_WaitRelease) {
                if (!lDown) g_WaitRelease = false;
            } else if (lDown) {
                POINT pt; GetCursorPos(&pt);
                COLORREF pickedColor = ReadPixel(hScreen, hMem, pt.x, pt.y);
                LampProfile& clp = GetCurrentLampPreset();
                g_TargetX = clp.targetX = pt.x;
                g_TargetY = clp.targetY = pt.y;
                clp.targetColor = pickedColor;
                g_TargetColor = pickedColor;
                g_Picking = false;

                SaveConfig();
                PostMessage(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
            }
            Sleep(10);
            continue;
        }

        if (g_SnipArmed) {
            if ((GetAsyncKeyState(g_SnipHotkey) & 0x8000) != 0) {
                g_SnipArmed = false;
                PostMessage(hMainWnd, GR_WM_START_SNIP, 0, 0);
            }
            Sleep(10);
            continue;
        }

        if (g_Binding || g_BindingQuickEdit || g_BindingGearShift || g_BindingSnip) {
            auto isMouseVk = [](int vk) {
                return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                       vk == VK_XBUTTON1 || vk == VK_XBUTTON2;
            };
            auto isModifierVk = [](int vk) {
                return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
                       vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
                       vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
                       vk == VK_LWIN || vk == VK_RWIN;
            };
            bool anyDown = false;
            for (int i = 1; i <= 255; ++i) {
                if (isMouseVk(i)) continue;
                if (GetAsyncKeyState(i) & 0x8000) { anyDown = true; break; }
            }
            if (anyDown && g_WaitRelease) {
                Sleep(1);
                continue;
            }
            g_WaitRelease = false;

            int capturedVk = 0;
            // Prefer the pressed key over modifier keys in Ctrl/Alt/Shift combinations.
            for (int pass = 0; pass < 2 && capturedVk == 0; ++pass) {
                for (int i = 1; i <= 255; ++i) {
                    if (isMouseVk(i)) continue;
                    if ((pass == 0 && isModifierVk(i)) || (pass == 1 && !isModifierVk(i))) continue;
                    if (GetAsyncKeyState(i) & 0x8000) { capturedVk = i; break; }
                }
            }
            if (capturedVk != 0) {
                if (g_Binding) { g_Hotkey = capturedVk; g_Binding = false; }
                else if (g_BindingQuickEdit) { g_QuickEditHotkey = capturedVk; g_BindingQuickEdit = false; }
                else if (g_BindingGearShift) { g_GearShiftHotkey = capturedVk; g_BindingGearShift = false; }
                else if (g_BindingSnip) { g_SnipHotkey = capturedVk; g_BindingSnip = false; }
                SaveConfig();
                PostMessage(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
            }
            Sleep(1);
            continue;
        }

        if (!running) {
            if (g_PendingKeyUpQpc > 0) {
                SendInput(1, &g_PendingKeyUpInput, sizeof(INPUT));
                g_PendingKeyUpQpc = 0;
            }
            timingFallback = false;
            previousShiftDownQpc = 0;
            currentGearIndex = 0;
            g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
            if (g_CurrentStatus.exchange(STATUS_WAITING_LAUNCH) != STATUS_WAITING_LAUNCH) {
                PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
            }
            Sleep(10);
            continue;
        }

        if (raceState == RACE_STATE_WAIT_START) {
            if (runStartW > 0 && runStartH > 0 && !runStartTpl.empty()) {
                if (MatchStartTemplate(hScreen, hTplDC, runStartX, runStartY, runStartW, runStartH, runStartTpl)) {
                    raceState = RACE_STATE_RACING;
                    raceStartQpc = QpcNow();
                    lastOnQpc = raceStartQpc;
                    currentGearIndex = 0;
                    g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
                    timingFallback = false;
                    previousShiftDownQpc = 0;
                    if (g_CurrentStatus.exchange(STATUS_RUNNING) != STATUS_RUNNING) {
                        PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
                    }
                } else {
                    Sleep(2);
                    continue;
                }
            } else {
                raceState = RACE_STATE_RACING;
                raceStartQpc = QpcNow();
                lastOnQpc = raceStartQpc;
                if (g_CurrentStatus.exchange(STATUS_RUNNING) != STATUS_RUNNING) {
                    PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
                }
            }
        }

        if (raceState == RACE_STATE_FINISHED) {
            const LONGLONG now = QpcNow();
            const LONGLONG lockoutTicks = SecondsToQpc((GEAR_FINISH_TIMEOUT_SECONDS + 3.0 > 8.0) ? (GEAR_FINISH_TIMEOUT_SECONDS + 3.0) : 8.0, qpcFreq);
            if (now - raceFinishQpc >= lockoutTicks) {
                if (runStartW > 0 && runStartH > 0 && !runStartTpl.empty()) {
                    if (!MatchStartTemplate(hScreen, hTplDC, runStartX, runStartY, runStartW, runStartH, runStartTpl)) {
                        raceState = RACE_STATE_WAIT_START;
                        currentGearIndex = 0;
                        g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
                                    timingFallback = false;
                        previousShiftDownQpc = 0;
                        if (g_CurrentStatus.exchange(STATUS_WAITING_START) != STATUS_WAITING_START) {
                            PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
                        }
                    }
                } else {
                    raceState = RACE_STATE_RACING;
                    raceStartQpc = now;
                    lastOnQpc = now;
                    currentGearIndex = 0;
                    g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
                    timingFallback = false;
                    previousShiftDownQpc = 0;
                    if (g_CurrentStatus.exchange(STATUS_RUNNING) != STATUS_RUNNING) {
                        PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);
                    }
                }
            }
            Sleep(10);
            continue;
        }

        if (currentGearIndex >= gearCount) {
            raceState = RACE_STATE_FINISHED;
            raceFinishQpc = QpcNow();
            continue;
        }

        if (currentGearIndex == 0 && startDelayTicks > 0) {
            const LONGLONG now = QpcNow();
            if (now - raceStartQpc < startDelayTicks) {
                lastOnQpc = now;
                _mm_pause();
                continue;
            }
        }

        bool shiftDue = false;
        LONGLONG shiftTarget = 0;
        if (timingFallback) {
            // Timing mode: the next gear's delay is measured from the previous
            // scheduled key-down moment, not from the lamp and not from key-up.
            shiftTarget = previousShiftDownQpc + gearDelayTicks[currentGearIndex];
            const LONGLONG timingNow = QpcNow();
            // If the fallback decision arrives after the scheduled target, shift now;
            // subsequent intervals then start from this actual shift, not a stale target.
            if (shiftTarget < timingNow) shiftTarget = timingNow;
            if (timingNow >= shiftTarget) {
                shiftDue = true;
            } else {
                Sleep(1);
                continue;
            }
        } else {
            const COLORREF lampPixel = ReadPixel(hScreen, hMem, runTargetX, runTargetY);
            const bool isLampOn = TargetOn(lampPixel, runTargetColor);
            if (isLampOn) {
                const LONGLONG detectionQpc = QpcNow();
                lastOnQpc = detectionQpc;
                shiftTarget = detectionQpc + gearDelayTicks[currentGearIndex];
                shiftDue = true;
            } else if (currentGearIndex > 0) {
                const LONGLONG now = QpcNow();
                if (now - lastOnQpc >= finishTimeoutTicks) {
                    raceState = RACE_STATE_FINISHED;
                    raceFinishQpc = now;
                    currentGearIndex = 0;
                    g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
                    timingFallback = false;
                    previousShiftDownQpc = 0;
                }
            }
        }

        if (shiftDue) {
            previousShiftDownQpc = shiftTarget;
            double holdMs = g_KeyHoldMinMs;
            if (g_KeyHoldMaxMs > g_KeyHoldMinMs) {
                static thread_local std::mt19937 gen(std::random_device{}());
                std::uniform_real_distribution<double> dist(g_KeyHoldMinMs, g_KeyHoldMaxMs);
                holdMs = dist(gen);
            }
            const LONGLONG holdTicks = SecondsToQpc(holdMs / 1000.0, qpcFreq);
            SendKeyAtQpc(shiftTarget, holdTicks, keyDown, keyUp);

            ++currentGearIndex;
            g_CurrentGearIndexAtomic.store(currentGearIndex, std::memory_order_relaxed);
            PostMessage(hMainWnd, GR_WM_UPDATE_STATUS, 0, 0);

            if (currentGearIndex >= gearCount) {
                raceState = RACE_STATE_FINISHED;
                raceFinishQpc = QpcNow();
                continue;
            }

            if (!timingFallback) {
                // Stuck Lamp Wait starts at the actual scheduled key-down time.
                // If the lamp turns OFF before the deadline, stay in pulse mode.
                // If it is still ON at the deadline, switch permanently to timing
                // mode for the remaining gears in this run.
                const LONGLONG timeoutLimit = shiftTarget + stuckTimeoutTicks;
                bool turnedOff = false;
                while (g_MacroRunning) {
                    const LONGLONG now = QpcNow();
                    ProcessPendingKeyUp(now);
                    if (now < shiftTarget) {
                        _mm_pause();
                        continue;
                    }
                    const COLORREF p = ReadPixel(hScreen, hMem, runTargetX, runTargetY);
                    if (!TargetOn(p, runTargetColor)) {
                        turnedOff = true;
                        break;
                    }
                    lastOnQpc = now;
                    if (now >= timeoutLimit) break;
                    _mm_pause();
                }
                timingFallback = !turnedOff && g_MacroRunning;
            }
        }
    }

    SelectObject(hMem, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(hMem);

    SelectObject(hTplDC, oldTplBmp);
    DeleteObject(hTplBmp);
    DeleteDC(hTplDC);

    ReleaseDC(NULL, hScreen);

    SetThreadPriorityBoost(currentThread, FALSE);
    SetThreadPriority(currentThread, THREAD_PRIORITY_NORMAL);
    timeEndPeriod(1);
}

// ======================== ОВЕРЛЕЙ НОЖНИЦ (ДВОЙНАЯ БУФЕРИЗАЦИЯ) ========================
HWND hSnipWnd = NULL;
HBITMAP hFrozenBitmap = NULL;
bool g_IsSelecting = false;
POINT g_SelectStart = { 0, 0 };
POINT g_SelectEnd = { 0, 0 };
bool g_ROIMoving = false;
POINT g_ROIMoveOffset = {0,0};
RECT g_ROIPreview = {0,0,NeedleEngine::ROI_W,NeedleEngine::ROI_H};
HWND g_hNeedlePreviewWnd = nullptr;
int g_pendingROI_X = 0, g_pendingROI_Y = 0;
int g_previousROI_X = 0, g_previousROI_Y = 0;
bool g_previousROI_Had = false;
static constexpr int NEEDLE_PREVIEW_CONFIRM = 7101;
static constexpr int NEEDLE_PREVIEW_CANCEL = 7102;

LRESULT CALLBACK SnipWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SETCURSOR:
        SetCursor(LoadCursor(NULL, g_NeedleSelectionMode == 1 ? IDC_SIZEALL : IDC_CROSS));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            g_NeedleSelectionMode=0;
            g_SnipArmed=false;
            DestroyWindow(hWnd);
            g_WindowHidden=false;
            HWND restoreWnd=g_hostWindow?g_hostWindow:hMainWnd;
            ShowWindow(restoreWnd,SW_RESTORE); SetForegroundWindow(restoreWnd);
            return 0;
        }
        if (wParam == VK_RETURN && g_NeedleSelectionMode == 1) {
            g_pendingROI_X = g_ROIPreview.left; g_pendingROI_Y = g_ROIPreview.top;
            NeedleAreaPreset& current = GetCurrentNeedleAreaPreset();
            g_previousROI_Had = current.hasROI; g_previousROI_X = current.roiX; g_previousROI_Y = current.roiY;
            DestroyWindow(hWnd);
            g_NeedleSelectionMode = 0;
            NeedleEngine::ConfigureROI(g_pendingROI_X, g_pendingROI_Y);
            NeedleEngine::StartWorker();
            // Preview is opened by the helper below after the snipping overlay is gone.
            PostMessage(hMainWnd, GR_WM_START_SNIP, 1, 0);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN: {
        const int mx=GET_X_LPARAM(lParam), my=GET_Y_LPARAM(lParam);
        if(g_NeedleSelectionMode==1) {
            g_ROIMoving=true;
            g_ROIMoveOffset.x=mx-g_ROIPreview.left; g_ROIMoveOffset.y=my-g_ROIPreview.top;
            SetCapture(hWnd); InvalidateRect(hWnd,NULL,FALSE); return 0;
        }
        g_IsSelecting = true;
        g_SelectStart.x = mx; g_SelectStart.y = my; g_SelectEnd = g_SelectStart;
        SetCapture(hWnd); return 0;
    }
    case WM_MOUSEMOVE: {
        if(g_ROIMoving && g_NeedleSelectionMode==1) {
            int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
            int x=GET_X_LPARAM(lParam)-g_ROIMoveOffset.x, y=GET_Y_LPARAM(lParam)-g_ROIMoveOffset.y;
            x=std::clamp(x,0,std::max(0,sw-NeedleEngine::ROI_W)); y=std::clamp(y,0,std::max(0,sh-NeedleEngine::ROI_H));
            g_ROIPreview={x,y,x+NeedleEngine::ROI_W,y+NeedleEngine::ROI_H}; InvalidateRect(hWnd,NULL,FALSE); return 0;
        }
        if (g_IsSelecting) {
            g_SelectEnd.x = GET_X_LPARAM(lParam);
            g_SelectEnd.y = GET_Y_LPARAM(lParam);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        break;
    }
    case WM_LBUTTONUP: {
        if(g_ROIMoving && g_NeedleSelectionMode==1) {
            g_ROIMoving=false; ReleaseCapture();
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0; // Selection is confirmed with Enter, never on mouse release.
        }
        if (g_IsSelecting) {
            g_IsSelecting = false;
            ReleaseCapture();
            g_SelectEnd.x = GET_X_LPARAM(lParam);
            g_SelectEnd.y = GET_Y_LPARAM(lParam);

            int x = (std::min)(g_SelectStart.x, g_SelectEnd.x);
            int y = (std::min)(g_SelectStart.y, g_SelectEnd.y);
            int w = std::abs(g_SelectEnd.x - g_SelectStart.x);
            int h = std::abs(g_SelectEnd.y - g_SelectStart.y);

            if (w >= 4 && h >= 4 && hFrozenBitmap) {
                HDC hScreen = GetDC(NULL);
                HDC memSrc = CreateCompatibleDC(hScreen);
                HGDIOBJ oldSrc = SelectObject(memSrc, hFrozenBitmap);

                std::vector<COLORREF> captured;
                captured.reserve(w * h);
                for (int py = 0; py < h; ++py) {
                    for (int px = 0; px < w; ++px) {
                        captured.push_back(GetPixel(memSrc, x + px, y + py));
                    }
                }

                SelectObject(memSrc, oldSrc);
                DeleteDC(memSrc);
                ReleaseDC(NULL, hScreen);

                if (g_NeedleSelectionMode == 1) {
                    int cx=x+w/2, cy=y+h/2;
                    int rx=std::clamp(cx-NeedleEngine::ROI_W/2,0,std::max(0,GetSystemMetrics(SM_CXSCREEN)-NeedleEngine::ROI_W));
                    int ry=std::clamp(cy-NeedleEngine::ROI_H/2,0,std::max(0,GetSystemMetrics(SM_CYSCREEN)-NeedleEngine::ROI_H));
                    NeedleAreaPreset& np=GetCurrentNeedleAreaPreset();
                    if (!np.hasROI || np.roiX!=rx || np.roiY!=ry) np.calibrationValid=false;
                    np.roiX=rx; np.roiY=ry; np.hasROI=true;
                    SaveNeedleGearConfig();
                    NeedleEngine::ConfigureROI(rx,ry);
                    NeedleEngine::StartWorker();
                } else if (g_NeedleSelectionMode == 2) {
                    NeedleAreaPreset& np=GetCurrentNeedleAreaPreset();
                    np.startX=x; np.startY=y; np.startW=w; np.startH=h; np.startTemplate=captured;
                    NeedleEngine::SetStartIndicator(x,y,w,h,captured);
                    SaveNeedleGearConfig();
                } else {
                    LampProfile& clp = GetCurrentLampPreset();
                    g_StartX = clp.startX = x;
                    g_StartY = clp.startY = y;
                    g_StartW = clp.startW = w;
                    g_StartH = clp.startH = h;
                    g_StartTemplate = clp.startTemplate = captured;
                    SaveConfig();
                }
                g_NeedleSelectionMode=0;
            }

            DestroyWindow(hWnd);
            g_WindowHidden = false;
            HWND restoreWnd = g_hostWindow ? g_hostWindow : hMainWnd;
            ShowWindow(restoreWnd, SW_RESTORE);
            SetForegroundWindow(restoreWnd);
            PostMessage(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
            return 0;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc; GetClientRect(hWnd, &rc);
        int scrW = rc.right - rc.left;
        int scrH = rc.bottom - rc.top;

        HDC backDC = CreateCompatibleDC(hdc);
        HBITMAP backBmp = CreateCompatibleBitmap(hdc, scrW, scrH);
        HGDIOBJ oldBackBmp = SelectObject(backDC, backBmp);

        HDC memDC = CreateCompatibleDC(hdc);
        HGDIOBJ oldBmp = SelectObject(memDC, hFrozenBitmap);
        BitBlt(backDC, 0, 0, scrW, scrH, memDC, 0, 0, SRCCOPY);

        Gdiplus::Graphics g(backDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        Gdiplus::SolidBrush dimBrush(Gdiplus::Color(110, 0, 0, 0));
        g.FillRectangle(&dimBrush, 0, 0, scrW, scrH);

        if(g_NeedleSelectionMode==1) {
            const int rw=NeedleEngine::ROI_W, rh=NeedleEngine::ROI_H;
            BitBlt(backDC,g_ROIPreview.left,g_ROIPreview.top,rw,rh,memDC,g_ROIPreview.left,g_ROIPreview.top,SRCCOPY);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::Pen roiPen(Gdiplus::Color(255,80,220,240),1.5f);
            g.DrawRectangle(&roiPen,(Gdiplus::REAL)g_ROIPreview.left,(Gdiplus::REAL)g_ROIPreview.top,
                            (Gdiplus::REAL)rw-1.0f,(Gdiplus::REAL)rh-1.0f);

            // Top pill directly above the 270x270 square instructing to press Enter
            const float bannerW = (float)rw;
            const float bannerH = 26.0f;
            const float bannerX = (float)g_ROIPreview.left;
            const float bannerY = std::max(6.0f, (float)g_ROIPreview.top - bannerH - 6.0f);
            std::unique_ptr<Gdiplus::GraphicsPath> bannerPath(UgRoundPath(bannerX, bannerY, bannerW, bannerH, 7.0f));
            Gdiplus::SolidBrush bannerBg(Gdiplus::Color(240, GetRValue(UG_CLR_CARD), GetGValue(UG_CLR_CARD), GetBValue(UG_CLR_CARD)));
            g.FillPath(&bannerBg, bannerPath.get());

            Gdiplus::Font bannerFont(L"Segoe UI", 11.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush bannerText(Gdiplus::Color(255, GetRValue(CLR_TEXT), GetGValue(CLR_TEXT), GetBValue(CLR_TEXT)));
            Gdiplus::StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            g.DrawString(L"Press Enter to lock area  \x00B7  Esc to cancel", -1, &bannerFont,
                         Gdiplus::RectF(bannerX, bannerY, bannerW, bannerH), &sf, &bannerText);
            g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        } else if (g_IsSelecting) {
            int x = (std::min)(g_SelectStart.x, g_SelectEnd.x);
            int y = (std::min)(g_SelectStart.y, g_SelectEnd.y);
            int w = std::abs(g_SelectEnd.x - g_SelectStart.x);
            int h = std::abs(g_SelectEnd.y - g_SelectStart.y);

            if (w > 0 && h > 0) {
                BitBlt(backDC, x, y, w, h, memDC, x, y, SRCCOPY);

                Gdiplus::Pen pen(Gdiplus::Color(255, 80, 220, 240), 2.0f);
                g.DrawRectangle(&pen, x, y, w, h);
            }
        }

        SelectObject(memDC, oldBmp);
        DeleteDC(memDC);

        BitBlt(hdc, 0, 0, scrW, scrH, backDC, 0, 0, SRCCOPY);

        SelectObject(backDC, oldBackBmp);
        DeleteObject(backBmp);
        DeleteDC(backDC);

        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_DESTROY: {
        if (hFrozenBitmap) {
            DeleteObject(hFrozenBitmap);
            hFrozenBitmap = NULL;
        }
        hSnipWnd = NULL;
        g_SnipArmed = false;
        if (hMainWnd && IsWindow(hMainWnd)) PostMessageW(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
        break;
    }
    }
    return DefWindowProcA(hWnd, msg, wParam, lParam);
}

static void CloseNeedlePreview(bool accept) {
    if (accept) {
        NeedleAreaPreset& ap = GetCurrentNeedleAreaPreset();
        NeedleGearPreset& gp = GetCurrentNeedleGearPreset();
        if (!ap.hasROI || ap.roiX!=g_pendingROI_X || ap.roiY!=g_pendingROI_Y)
            ap.calibrationValid=false;
        ap.roiX = g_pendingROI_X; ap.roiY = g_pendingROI_Y; ap.hasROI = true;
        NeedleEngine::SetGearCount(gp.gearCount);
        NeedleEngine::SetThresholds(gp.thresholds);
        NeedleEngine::SetStartDelay(gp.startDelayMs);
        NeedleEngine::g_pressDurationMs = g_KeyHoldMinMs;
        NeedleEngine::SetShiftKey(g_GearShiftHotkey);
        NeedleEngine::SetStartIndicator(ap.startX,ap.startY,ap.startW,ap.startH,ap.startTemplate);
        NeedleEngine::ConfigureROI(ap.roiX,ap.roiY);
        if(ap.calibrationValid) {
            NeedleEngine::RestoreCalibration(ap.calibrationCx,ap.calibrationCy,ap.calibrationRadius,
                ap.calibrationZeroAngle,ap.calibrationSweepSpan,ap.calibrationSweepDir,ap.calibrationTickAngles);
        } else {
            int cx=0, cy=0, radius=0, dir=1;
            double zero=0.0, span=0.0;
            std::array<double,23> ticks{};
            if(NeedleEngine::GetCalibration(cx,cy,radius,zero,span,dir,ticks)) {
                ap.calibrationCx=cx; ap.calibrationCy=cy; ap.calibrationRadius=radius;
                ap.calibrationZeroAngle=zero; ap.calibrationSweepSpan=span;
                ap.calibrationSweepDir=dir; ap.calibrationTickAngles=ticks;
                ap.calibrationValid=true;
            }
        }
        NeedleEngine::StartWorker();
        SaveNeedleGearConfig();
    } else {
        if (g_previousROI_Had) {
            NeedleEngine::ConfigureROI(g_previousROI_X, g_previousROI_Y);
        } else NeedleEngine::ResetROI();
    }
    if (g_hNeedlePreviewWnd && IsWindow(g_hNeedlePreviewWnd)) {
        HWND w = g_hNeedlePreviewWnd; g_hNeedlePreviewWnd = nullptr;
        DestroyWindow(w);
    }
    if (!accept) {
        NeedleAreaPreset& ap = GetCurrentNeedleAreaPreset();
        if (ap.hasROI) { NeedleEngine::ConfigureROI(ap.roiX, ap.roiY); NeedleEngine::StartWorker(); }
    }
    g_WindowHidden = false;
    HWND restoreWnd = g_hostWindow ? g_hostWindow : hMainWnd;
    ShowWindow(restoreWnd, SW_RESTORE); SetForegroundWindow(restoreWnd);
    PostMessage(hMainWnd, GR_WM_UPDATE_UI, 0, 0);
}

static constexpr int NEEDLE_PREVIEW_TOP_CLOSE = 7103;
static HWND g_hPreviewBtnConfirm = nullptr;
static HWND g_hPreviewBtnCancel = nullptr;
static HWND g_hPreviewBtnTopClose = nullptr;
static HWND g_hPreviewHoveredBtn = nullptr;
static WNDPROC g_OldPreviewBtnProc = nullptr;

static LRESULT CALLBACK NeedlePreviewBtnSubclass(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_MOUSEMOVE) {
        if (g_hPreviewHoveredBtn != hWnd) {
            HWND prev = g_hPreviewHoveredBtn;
            g_hPreviewHoveredBtn = hWnd;
            if (prev && IsWindow(prev)) InvalidateRect(prev, nullptr, FALSE);
            InvalidateRect(hWnd, nullptr, FALSE);
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
        }
    } else if (msg == WM_MOUSELEAVE) {
        if (g_hPreviewHoveredBtn == hWnd) {
            g_hPreviewHoveredBtn = nullptr;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
    }
    return CallWindowProcW(g_OldPreviewBtnProc, hWnd, msg, wp, lp);
}

static void DrawNeedlePreviewButton(LPDRAWITEMSTRUCT lpdis) {
    const int w = lpdis->rcItem.right - lpdis->rcItem.left;
    const int h = lpdis->rcItem.bottom - lpdis->rcItem.top;
    if (w <= 0 || h <= 0) return;

    const bool isPressed = (lpdis->itemState & ODS_SELECTED) != 0;
    const bool isHovered = (g_hPreviewHoveredBtn == lpdis->hwndItem);
    const int id = (int)lpdis->CtlID;
    const bool isTopClose = (id == NEEDLE_PREVIEW_TOP_CLOSE);

    HDC memDC = CreateCompatibleDC(lpdis->hDC);
    HBITMAP memBmp = CreateCompatibleBitmap(lpdis->hDC, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);
    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        const COLORREF parentSurf = isTopClose ? CLR_BG : UG_CLR_CARD;
        Gdiplus::SolidBrush surfBrush(UgColor(parentSurf));
        g.FillRectangle(&surfBrush, 0, 0, w, h);

        if (isTopClose) {
            Gdiplus::Color icCol = isPressed ? g_ugTheme.icon[2] :
                (isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC);
            Gdiplus::Pen pen(icCol, 1.8f);
            pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
            const float cx = w * 0.5f, cy = h * 0.5f;
            g.DrawLine(&pen, cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f);
            g.DrawLine(&pen, cx + 4.0f, cy - 4.0f, cx - 4.0f, cy + 4.0f);
        } else {
            UgDrawMatteButton(g, 0.0f, 0.0f, (float)w, (float)h, 8.0f, isHovered, isPressed, false, false);

            Gdiplus::Color icCol = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
            Gdiplus::Pen penIcon(icCol, 2.0f);
            penIcon.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
            penIcon.SetLineJoin(Gdiplus::LineJoinRound);
            const float cx = w * 0.5f, cy = h * 0.5f;
            if (id == NEEDLE_PREVIEW_CONFIRM) {
                g.DrawLine(&penIcon, cx - 5.0f, cy, cx - 1.5f, cy + 4.0f);
                g.DrawLine(&penIcon, cx - 1.5f, cy + 4.0f, cx + 5.5f, cy - 4.5f);
            } else {
                const float sz = 4.5f;
                g.DrawLine(&penIcon, cx - sz, cy - sz, cx + sz, cy + sz);
                g.DrawLine(&penIcon, cx - sz, cy + sz, cx + sz, cy - sz);
            }
        }
    }
    BitBlt(lpdis->hDC, lpdis->rcItem.left, lpdis->rcItem.top, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

LRESULT CALLBACK NeedlePreviewWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    static constexpr int PW_W = 334;
    static constexpr int PW_H = 446;
    static constexpr int IMG_X = 32;
    static constexpr int IMG_Y = 64;

    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST: {
        POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &p);
        if (p.y >= 0 && p.y < 44 && p.x < PW_W - 44) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { CloseNeedlePreview(true); return 0; }
        if (wp == VK_ESCAPE) { CloseNeedlePreview(false); return 0; }
        break;
    case WM_CREATE: {
        SetWindowDisplayAffinity(hwnd, g_screenshotMode.load(std::memory_order_relaxed) ? 0 : UG_WDA_EXCLUDEFROMCAPTURE);
        UgApplyMatteWindowChrome(hwnd, g_ugTheme.dark);

        g_hPreviewBtnTopClose = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            PW_W - 40, 12, 26, 26, hwnd, (HMENU)(INT_PTR)NEEDLE_PREVIEW_TOP_CLOSE, GetModuleHandleW(nullptr), nullptr);
        g_hPreviewBtnConfirm = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            194, 386, 52, 32, hwnd, (HMENU)(INT_PTR)NEEDLE_PREVIEW_CONFIRM, GetModuleHandleW(nullptr), nullptr);
        g_hPreviewBtnCancel = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            254, 386, 52, 32, hwnd, (HMENU)(INT_PTR)NEEDLE_PREVIEW_CANCEL, GetModuleHandleW(nullptr), nullptr);

        for (HWND b : { g_hPreviewBtnTopClose, g_hPreviewBtnConfirm, g_hPreviewBtnCancel }) {
            if (!b) continue;
            SetWindowTheme(b, L"", L"");
            if (!g_OldPreviewBtnProc)
                g_OldPreviewBtnProc = (WNDPROC)SetWindowLongPtrW(b, GWLP_WNDPROC, (LONG_PTR)NeedlePreviewBtnSubclass);
            else
                SetWindowLongPtrW(b, GWLP_WNDPROC, (LONG_PTR)NeedlePreviewBtnSubclass);
        }
        SetTimer(hwnd, 1, 60, nullptr);
        return 0;
    }
    case WM_DRAWITEM: {
        auto* lpdis = reinterpret_cast<LPDRAWITEMSTRUCT>(lp);
        if (lpdis && lpdis->CtlType == ODT_BUTTON) {
            DrawNeedlePreviewButton(lpdis);
            return TRUE;
        }
        break;
    }
    case WM_TIMER: {
        static bool s_lastShotMode = false;
        const bool curShot = g_screenshotMode.load(std::memory_order_relaxed);
        if (curShot != s_lastShotMode) {
            s_lastShotMode = curShot;
            SetWindowDisplayAffinity(hwnd, curShot ? 0 : UG_WDA_EXCLUDEFROMCAPTURE);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == NEEDLE_PREVIEW_CONFIRM) { CloseNeedlePreview(true); return 0; }
        if (LOWORD(wp) == NEEDLE_PREVIEW_CANCEL || LOWORD(wp) == NEEDLE_PREVIEW_TOP_CLOSE) { CloseNeedlePreview(false); return 0; }
        break;
    case WM_CLOSE:
        CloseNeedlePreview(false);
        return 0;
    case WM_PAINT: {
        UgPaintBuffered(hwnd, [&](HDC dc) {
            RECT rc{};
            GetClientRect(hwnd, &rc);

            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

            // Borderless matte background
            Gdiplus::SolidBrush bgBrush(UgColor(CLR_BG));
            g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);

            // Custom header title matching main app typography
            Gdiplus::Font titleFont(L"Segoe UI", 12.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush titleBrush(UgColor(CLR_TEXT));
            Gdiplus::StringFormat leftSf;
            leftSf.SetAlignment(Gdiplus::StringAlignmentNear);
            leftSf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(L"TACHOMETER CALIBRATION", -1, &titleFont,
                         Gdiplus::RectF(18.0f, 12.0f, 250.0f, 26.0f), &leftSf, &titleBrush);

            // Main card container
            UgDrawCard(g, 16, 48, PW_W - 32, PW_H - 64);

            // Frame viewport border
            UgDrawField(g, IMG_X - 1, IMG_Y - 1, NeedleEngine::ROI_W + 2, NeedleEngine::ROI_H + 2, 6.0f);

            std::vector<NeedleEngine::Pixel> frame;
            int cx = NeedleEngine::ROI_W / 2, cy = NeedleEngine::ROI_H / 2, radius = 116;
            std::array<double, 23> ticks{};
            bool geom = false, tickReady = false, haveNeedle = false;
            double needle = 0.0;

            if (NeedleEngine::CopyPreviewData(frame, cx, cy, radius, ticks, geom, tickReady, needle, haveNeedle)) {
                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = NeedleEngine::ROI_W;
                bmi.bmiHeader.biHeight = -NeedleEngine::ROI_H;
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;
                StretchDIBits(dc, IMG_X, IMG_Y, NeedleEngine::ROI_W, NeedleEngine::ROI_H,
                              0, 0, NeedleEngine::ROI_W, NeedleEngine::ROI_H,
                              frame.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);

                if (geom) {
                    Gdiplus::Pen dialPen(Gdiplus::Color(220, 80, 220, 240), 1.4f);
                    g.DrawEllipse(&dialPen,
                        (float)(IMG_X + cx - radius), (float)(IMG_Y + cy - radius),
                        (float)(radius * 2), (float)(radius * 2));

                    if (tickReady) {
                        Gdiplus::Pen tickPen(Gdiplus::Color(235, 80, 220, 240), 1.5f);
                        for (int i = 1; i <= 22; i++) {
                            double a = ticks[i] * 3.14159265358979323846 / 180.0;
                            float x1 = (float)IMG_X + cx + std::cos((float)a) * radius * 0.72f;
                            float y1 = (float)IMG_Y + cy + std::sin((float)a) * radius * 0.72f;
                            float x2 = (float)IMG_X + cx + std::cos((float)a) * radius * 0.92f;
                            float y2 = (float)IMG_Y + cy + std::sin((float)a) * radius * 0.92f;
                            g.DrawLine(&tickPen, x1, y1, x2, y2);
                        }
                    }

                    Gdiplus::SolidBrush centerBrush(Gdiplus::Color(255, 255, 210, 70));
                    g.FillEllipse(&centerBrush, (float)(IMG_X + cx - 3), (float)(IMG_Y + cy - 3), 6.0f, 6.0f);

                    if (haveNeedle) {
                        double a = needle * 3.14159265358979323846 / 180.0;
                        Gdiplus::Pen needlePen(Gdiplus::Color(255, 255, 90, 80), 2.2f);
                        needlePen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                        g.DrawLine(&needlePen,
                            (float)(IMG_X + cx), (float)(IMG_Y + cy),
                            (float)IMG_X + cx + std::cos((float)a) * radius * 0.78f,
                            (float)IMG_Y + cy + std::sin((float)a) * radius * 0.78f);
                    }
                }
            } else {
                Gdiplus::Font waitFont(L"Segoe UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush mutedBrush(UgColor(CLR_TEXT_MUTED));
                Gdiplus::StringFormat centerSf;
                centerSf.SetAlignment(Gdiplus::StringAlignmentCenter);
                centerSf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(L"Waiting for tachometer image...", -1, &waitFont,
                             Gdiplus::RectF((float)IMG_X, (float)IMG_Y, (float)NeedleEngine::ROI_W, (float)NeedleEngine::ROI_H),
                             &centerSf, &mutedBrush);
            }

            // Status & diagnostics in clean Segoe UI matching app theme
            const wchar_t* statusStr = !geom ? L"Detecting dial center & radius..." :
                                      (!tickReady ? L"Detecting 22 scale marks..." : L"Calibration ready");
            Gdiplus::Font statusFont(L"Segoe UI", 12.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush statusBrush(tickReady ? UgColor(g_ugTheme.ok) : UgColor(g_ugTheme.warn));
            Gdiplus::StringFormat centerSf;
            centerSf.SetAlignment(Gdiplus::StringAlignmentCenter);
            centerSf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(statusStr, -1, &statusFont,
                         Gdiplus::RectF(24.0f, 342.0f, (float)(PW_W - 48), 20.0f), &centerSf, &statusBrush);

            double liveRPM = 0.0;
            int analysisFPS = 0;
            bool calibrated = false, tracking = false;
            NeedleEngine::GetDiagnostics(liveRPM, analysisFPS, calibrated, tracking);
            wchar_t diagnostics[192]{};
            if (calibrated) {
                swprintf_s(diagnostics, L"RPM: %.0f   ·   Analysis: %d FPS", liveRPM, analysisFPS);
            } else {
                swprintf_s(diagnostics, L"RPM: —   ·   Analysis: %d FPS", analysisFPS);
            }
            Gdiplus::Font diagFont(L"Segoe UI", 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush diagBrush(UgColor(CLR_TEXT_MUTED));
            g.DrawString(diagnostics, -1, &diagFont,
                         Gdiplus::RectF(24.0f, 362.0f, (float)(PW_W - 48), 18.0f), &centerSf, &diagBrush);

            // Hint on the left of Confirm/Cancel buttons
            Gdiplus::Font hintFont(L"Segoe UI", 11.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            g.DrawString(L"Enter to save\nEsc to cancel", -1, &hintFont,
                         Gdiplus::RectF(32.0f, 386.0f, 150.0f, 32.0f), &leftSf, &diagBrush);
        });
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_hPreviewBtnConfirm = nullptr;
        g_hPreviewBtnCancel = nullptr;
        g_hPreviewBtnTopClose = nullptr;
        g_hPreviewHoveredBtn = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void OpenNeedlePreview() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = NeedlePreviewWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"NeedleCalibrationPreviewWindow";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        RegisterClassW(&wc);
        registered = true;
    }
    constexpr int PW_W = 334;
    constexpr int PW_H = 446;
    const int sx = std::max(10, (GetSystemMetrics(SM_CXSCREEN) - PW_W) / 2);
    const int sy = std::max(10, (GetSystemMetrics(SM_CYSCREEN) - PW_H) / 2);
    g_hNeedlePreviewWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"NeedleCalibrationPreviewWindow", L"",
        WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        sx, sy, PW_W, PW_H,
        g_hostWindow ? g_hostWindow : hMainWnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (g_hNeedlePreviewWnd) {
        ShowWindow(g_hNeedlePreviewWnd, SW_SHOW);
        UpdateWindow(g_hNeedlePreviewWnd);
        SetForegroundWindow(g_hNeedlePreviewWnd);
        SetFocus(g_hNeedlePreviewWnd);
    }
}

void StartSnippingOverlay() {
    if (g_NeedleSelectionMode == 1) {
        const NeedleAreaPreset& np = GetCurrentNeedleAreaPreset();
        int x = np.hasROI ? np.roiX : std::max(0,(GetSystemMetrics(SM_CXSCREEN)-NeedleEngine::ROI_W)/2);
        int y = np.hasROI ? np.roiY : std::max(0,(GetSystemMetrics(SM_CYSCREEN)-NeedleEngine::ROI_H)/2);
        g_ROIPreview = {x,y,x+NeedleEngine::ROI_W,y+NeedleEngine::ROI_H};
    }
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    if(g_NeedleSelectionMode==1) {
        const auto& np=GetCurrentNeedleAreaPreset();
        int x=np.hasROI?np.roiX:(sw-NeedleEngine::ROI_W)/2, y=np.hasROI?np.roiY:(sh-NeedleEngine::ROI_H)/2;
        x=std::clamp(x,0,std::max(0,sw-NeedleEngine::ROI_W)); y=std::clamp(y,0,std::max(0,sh-NeedleEngine::ROI_H));
        g_ROIPreview={x,y,x+NeedleEngine::ROI_W,y+NeedleEngine::ROI_H}; g_ROIMoving=false;
    }

    HDC hScreen = GetDC(NULL);
    HDC hMem = CreateCompatibleDC(hScreen);
    if (hFrozenBitmap) DeleteObject(hFrozenBitmap);
    hFrozenBitmap = CreateCompatibleBitmap(hScreen, sw, sh);
    HGDIOBJ oldBmp = SelectObject(hMem, hFrozenBitmap);
    BitBlt(hMem, 0, 0, sw, sh, hScreen, 0, 0, SRCCOPY);
    SelectObject(hMem, oldBmp);
    DeleteDC(hMem);
    ReleaseDC(NULL, hScreen);

    static bool s_SnipRegistered = false;
    if (!s_SnipRegistered) {
        WNDCLASSA wc = { 0 };
        wc.lpfnWndProc = SnipWndProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = "StealthSnipOverlayClass";
        wc.hCursor = LoadCursor(NULL, IDC_CROSS);
        RegisterClassA(&wc);
        s_SnipRegistered = true;
    }

    hSnipWnd = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW, "StealthSnipOverlayClass", "",
        WS_POPUP, 0, 0, sw, sh, NULL, NULL, GetModuleHandle(NULL), NULL);

    ShowWindow(hSnipWnd, SW_SHOW);
    SetForegroundWindow(hSnipWnd);
    SetFocus(hSnipWnd); // Enter/Escape must be handled by the selection overlay.
}

void UpdateStatusText() {
    if (g_NeedleMode) {
        SetFontIfChanged(hStatusLbl, hBoldFont);
        const bool armed = NeedleEngine::IsTracking();
        const bool startSeen = NeedleEngine::IsStartActive();
        char text[64]{};
        if (!armed) std::snprintf(text, sizeof(text), "WAITING LAUNCH");
        else if (!startSeen) std::snprintf(text, sizeof(text), "WAITING START");
        else std::snprintf(text, sizeof(text), "RUNNING [G%d]", NeedleEngine::CurrentShiftStage()+1);
        if (SetTextIfChangedA(hStatusLbl, text)) InvalidateRect(hStatusLbl, nullptr, FALSE);
        return;
    }
    int st = g_CurrentStatus.load();
    bool changed = false;
    switch (st) {
        case STATUS_WAITING_LAUNCH:
            SetFontIfChanged(hStatusLbl, hBoldFont);
            changed = SetTextIfChangedA(hStatusLbl, "WAITING LAUNCH");
            break;
        case STATUS_WAITING_START:
            SetFontIfChanged(hStatusLbl, hBoldFont);
            changed = SetTextIfChangedA(hStatusLbl, "WAITING START");
            break;
        case STATUS_RUNNING: {
            int gIdx = g_CurrentGearIndexAtomic.load(std::memory_order_relaxed);
            char buf[64];
            snprintf(buf, sizeof(buf), "RUNNING [G%d]", gIdx + 1);
            SetFontIfChanged(hStatusLbl, hBoldFont);
            changed = SetTextIfChangedA(hStatusLbl, buf);
            break;
        }
    }
    if (changed) InvalidateRect(hStatusLbl, NULL, FALSE);
}

void ApplyArrowStep(int ctlId, int ticksHeld) {
    if (g_NeedleMode) {
        NeedleGearPreset& np=GetCurrentNeedleGearPreset();
        if (ctlId==GR_ID_START_UP || ctlId==GR_ID_START_DN) {
            const double step=(GetAsyncKeyState(VK_CONTROL)&0x8000)?100.0:10.0;
            np.startDelayMs += (ctlId==GR_ID_START_UP ? step : -step);
            np.startDelayMs=std::clamp(np.startDelayMs,0.0,60000.0);
            g_LoadingData=true; SetTextIfChangedA(hEdtStartDelay,FormatDouble(np.startDelayMs)); g_LoadingData=false;
            NeedleEngine::SetStartDelay(np.startDelayMs); SaveNeedleGearConfig(); return;
        }
        bool up=(ctlId>=GR_ID_GEAR_UP_BASE && ctlId<GR_ID_GEAR_UP_BASE+10);
        bool dn=(ctlId>=GR_ID_GEAR_DN_BASE && ctlId<GR_ID_GEAR_DN_BASE+10);
        if(up||dn) {
            int idx=up ? ctlId-GR_ID_GEAR_UP_BASE : ctlId-GR_ID_GEAR_DN_BASE;
            if(idx<0||idx>=np.gearCount||idx>=10) return;
            const double step=10.0;
            np.thresholds[idx]=std::clamp(np.thresholds[idx]+(up?step:-step),500.0,20000.0);
            g_LoadingData=true; SetTextIfChangedA(hGearEdt[idx],FormatDouble(np.thresholds[idx])); g_LoadingData=false;
            NeedleEngine::SetThresholds(np.thresholds); SaveNeedleGearConfig(); return;
        }
        return;
    }

    Preset& pr = GetCurrentPreset();

    if (ctlId == GR_ID_START_UP || ctlId == GR_ID_START_DN) {
        double dStep = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 100.0 : 10.0;
        if (ticksHeld > 25) dStep *= 5.0;
        else if (ticksHeld > 12) dStep *= 2.0;

        if (ctlId == GR_ID_START_UP) pr.startDelayMs += dStep;
        else {
            pr.startDelayMs -= dStep;
            if (pr.startDelayMs < 0.0) pr.startDelayMs = 0.0;
        }
        g_LoadingData = true;
        SetTextIfChangedA(hEdtStartDelay, FormatDouble(pr.startDelayMs));
        g_LoadingData = false;
        SaveConfig();
        return;
    }

    bool isUp = (ctlId >= GR_ID_GEAR_UP_BASE && ctlId < GR_ID_GEAR_UP_BASE + GR_MAX_GEARS);
    int idx = isUp ? (ctlId - GR_ID_GEAR_UP_BASE) : (ctlId - GR_ID_GEAR_DN_BASE);
    if (idx < 0 || idx >= GR_MAX_GEARS || idx >= (int)pr.gears.size()) return;

    double step = 0.0001;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) {
        step = 0.001;
    } else {
        if (ticksHeld > 30) step = 0.005;
        else if (ticksHeld > 18) step = 0.002;
        else if (ticksHeld > 8) step = 0.0005;
    }

    if (isUp) {
        pr.gears[idx].delay += step;
    } else {
        pr.gears[idx].delay -= step;
        if (pr.gears[idx].delay < 0.00001) pr.gears[idx].delay = 0.00001;
    }

    g_LoadingData = true;
    SetWindowTextA(hGearEdt[idx], FormatDouble(pr.gears[idx].delay).c_str());
    g_LoadingData = false;
    SaveConfig();
}

void StopArrowHold() {
    if (g_HeldArrowWnd) {
        KillTimer(hMainWnd, GR_TIMER_ARROW_REPEAT);
        ReleaseCapture();
        g_HeldArrowWnd = NULL;
        g_HeldArrowId = 0;
        g_HeldRepeatTicks = 0;
        SaveConfig();
    }
}

// RAII helper for UpdateLayout(): collects the changed rectangles while the
// layout pass runs and, when it ends, repaints only that region.
struct GearLayoutPaintScope {
    HWND wnd;
    LayoutDirtyTracker saved;
    explicit GearLayoutPaintScope(HWND w) : wnd(w), saved(t_layoutDirty) {
        t_layoutDirty.parent = w;
        t_layoutDirty.any = false;
        t_layoutDirty.rc = RECT{ 0, 0, 0, 0 };
    }
    ~GearLayoutPaintScope() {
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
};

// Grows/shrinks the page window and marks the strip that appeared or vanished.
static bool GearResizePage(int newHeight) {
    RECT cur{};
    GetWindowRect(hMainWnd, &cur);
    const int oldHeight = cur.bottom - cur.top;
    const bool changed = SetWindowBoundsIfChanged(hMainWnd, 0, HOST_BAR_H, HOST_W, newHeight);
    if (changed) {
        // Start 40 px above the old bottom edge so the card border that used to sit there is repainted too.
        RECT strip{ 0, std::max(0, std::min(oldHeight, newHeight) - 40), HOST_W, std::max(oldHeight, newHeight) };
        LayoutDirtyUnion(strip);
    }
    return changed;
}

void UpdateLayout() {
    if (!hMainWnd) return;
    GearLayoutPaintScope paintScope(hMainWnd);
    if(hBtnClose && (GetWindowLongPtrW(hBtnClose,GWL_STYLE)&WS_VISIBLE)) SetControlVisible(hBtnClose,false);
    if(hBtnMinimize && (GetWindowLongPtrW(hBtnMinimize,GWL_STYLE)&WS_VISIBLE)) SetControlVisible(hBtnMinimize,false);
    SetTextIfChangedA(hBtnGearMode, "LAMP");
    SetTextIfChangedA(hBtnGearModeNeedle, "NEEDLE");

    // Never use the obsolete duplicate Needle controls. The original Gear controls
    // are shared by both modes so positions and painting stay identical.
    SetControlVisible(hCmbNeedlePreset,false); SetControlVisible(hEdtNewNeedle,false); SetControlVisible(hLblDelNeedle,false);
    SetControlVisible(hBtnNewNeedle,false); SetControlVisible(hBtnDelNeedle,false); SetControlVisible(hBtnRenNeedle,false);
    SetControlVisible(hLblNeedleROI,false); SetControlVisible(hBtnNeedleROI,false);
    SetControlVisible(hLblNeedleStart,false); SetControlVisible(hBtnNeedleStart,false);
    SetControlVisible(hLblNeedleDuration,false); SetControlVisible(hEdtNeedleDuration,false);
    for(int i=0;i<10;++i) { SetControlVisible(hNeedleThresholdLbl[i],false); SetControlVisible(hNeedleThresholdEdt[i],false); SetControlVisible(hNeedleThresholdUp[i],false); SetControlVisible(hNeedleThresholdDn[i],false); }

    // One preset row = combo / rename edit / delete prompt + three square buttons
    // (or two wide confirm/cancel buttons while an action is active).
    auto layoutPresetRow = [&](int rowY, HWND cmb, HWND edt, HWND lbl, HWND bNew, HWND bDel, HWND bRen,
                               bool action, bool editing, bool deleting) {
        SetWindowBoundsIfChanged(cmb,UgUi::InnerX,rowY,UgUi::PresetComboW,180);
        SetWindowBoundsIfChanged(edt,36,rowY+7,136,18);
        SetWindowBoundsIfChanged(lbl,UgUi::InnerX,rowY,UgUi::PresetComboW,UgUi::RowH);
        if(action) {
            SetWindowBoundsIfChanged(bRen,183,rowY,48,32);
            SetWindowBoundsIfChanged(bNew,239,rowY,48,32);
            SetControlVisible(bRen,true); SetControlVisible(bNew,true); SetControlVisible(bDel,false);
        } else {
            SetWindowBoundsIfChanged(bNew,183,rowY,32,32);
            SetWindowBoundsIfChanged(bDel,219,rowY,32,32);
            SetWindowBoundsIfChanged(bRen,255,rowY,32,32);
            SetControlVisible(bNew,true); SetControlVisible(bDel,true); SetControlVisible(bRen,true);
        }
        SetControlVisible(cmb,!deleting&&!editing);
        SetControlVisible(edt,editing);
        SetControlVisible(lbl,deleting);
    };
    auto hideLampRow = [&]() {
        SetControlVisible(hCmbLampPreset,false); SetControlVisible(hEdtNewLamp,false); SetControlVisible(hLblDelLamp,false);
        SetControlVisible(hBtnNewLamp,false); SetControlVisible(hBtnDelLamp,false); SetControlVisible(hBtnRenLamp,false);
    };
    auto hideSharedRow = [&]() {
        SetControlVisible(hCmbPreset,false); SetControlVisible(hEdtNewPreset,false); SetControlVisible(hLblDelPreset,false);
        SetControlVisible(hBtnNewPreset,false); SetControlVisible(hBtnDelPreset,false); SetControlVisible(hBtnRenPreset,false);
    };

    if (g_InSettings) {
        // Settings page: a 36 px tab strip (Hotkeys / Gear / General) and one card per tab. The page
        // height is the same for every tab, so the window never changes size when you switch.
        const int tab = std::clamp(g_SettingsTab, 0, 2);
        const int cardTop = 52;
        const int rowH = UgUi::RowH, labelX = UgUi::InnerX, bindX = 209, bindW = 78, bindH = 24;
        const int hkPitch = 34;
        auto rowY = [&](int idx) { return cardTop + UgUi::FirstRowDy + idx * (rowH + UgUi::Gap); };
        auto hkRowY = [&](int idx) { return cardTop + UgUi::FirstRowDy - 2 + idx * hkPitch; };
        static int s_lastTab = -1;
        if (tab != s_lastTab) { s_lastTab = tab; LayoutDirtyUnion(RECT{ 0, 40, HOST_W, 520 }); }   // the whole content area changes

        // Tab strip: three touching cells.
        for (HWND h : { hBtnTabHotkeys, hBtnTabGear, hBtnTabGeneral }) SetControlVisible(h, true);
        SetWindowBoundsIfChanged(hBtnTabHotkeys,20,4,93,28);
        SetWindowBoundsIfChanged(hBtnTabGear,113,4,94,28);
        SetWindowBoundsIfChanged(hBtnTabGeneral,207,4,93,28);
        SetControlVisible(hBtnSettings,false);
        SetControlVisible(hStatusLbl,false);
        SetControlVisible(hBtnBack,false);
        SetControlVisible(hLblStartDelay,false); SetControlVisible(hEdtStartDelay,false);
        SetControlVisible(hStartBtnUp,false); SetControlVisible(hStartBtnDn,false);
        for(int i=0;i<GR_MAX_GEARS;++i) {
            SetControlVisible(hGearLbl[i],false); SetControlVisible(hGearEdt[i],false);
            SetControlVisible(hGearBtnUp[i],false); SetControlVisible(hGearBtnDn[i],false);
        }
        SetControlVisible(hBtnAdd,false); SetControlVisible(hBtnSub,false); SetControlVisible(hBtnCopyPreset,false); SetControlVisible(hBtnPastePreset,false);

        // ---- Hotkeys: eight rows, label (with the current key) + Bind
        {
            struct HkRow { HWND lbl, btn; };
            const HkRow rows[8] = {
                { hLblHide, hBtnBindHide }, { hLblRun, hBtnBind }, { hLblQuickEdit, hBtnBindQuickEdit }, { hLblGearShift, hBtnBindGearShift },
                { hStartInfoLbl, hBtnBindSnip }, { hLblWarmRecord, hBtnWarmRecord }, { hLblWarmPlay, hBtnWarmPlay }, { hLblClickEngine, hBtnClickEngine } };
            for (int i = 0; i < 8; ++i) {
                const int hy = hkRowY(i);
                SetControlVisible(rows[i].lbl, tab == 0);
                SetControlVisible(rows[i].btn, tab == 0);
                SetWindowBoundsIfChanged(rows[i].lbl, labelX, hy, 168, 28);
                SetWindowBoundsIfChanged(rows[i].btn, bindX, hy + 2, bindW, bindH);
            }
        }

        // ---- Gear: mode switch, preset, area rows, Click Duration, Stuck Lamp Wait
        const bool gearTab = (tab == 1);
        const int yMode = rowY(0), yPreset = rowY(1), yInfo = rowY(2), yStartArea = rowY(3), yHold = rowY(4), yStuck = rowY(5);
        SetControlVisible(hLblGearMode, gearTab); SetControlVisible(hBtnGearMode, gearTab); SetControlVisible(hBtnGearModeNeedle, gearTab);
        SetControlVisible(hInfoLbl, gearTab); SetControlVisible(hBtnPick, gearTab);
        SetControlVisible(hLblStartArea, gearTab); SetControlVisible(hBtnPickStart, gearTab);
        SetControlVisible(hLblKeyHold, gearTab); SetControlVisible(hEdtKeyHold, gearTab);
        SetControlVisible(hBtnKeyHoldDn, gearTab); SetControlVisible(hBtnKeyHoldUp, gearTab);
        SetControlVisible(hLblStuckTimeout, gearTab); SetControlVisible(hEdtStuckTimeout, gearTab);
        SetControlVisible(hBtnStuckDn, gearTab); SetControlVisible(hBtnStuckUp, gearTab);
        SetWindowBoundsIfChanged(hLblGearMode,labelX,yMode,120,rowH);
        SetWindowBoundsIfChanged(hBtnGearModeNeedle,167,yMode+4,58,24);   // unified 124x30 switch (58px cells) matching main page
        SetWindowBoundsIfChanged(hBtnGearMode,225,yMode+4,58,24);
        hideSharedRow();
        if (gearTab) {
            if(g_NeedleMode) {
                layoutPresetRow(yPreset,hCmbLampPreset,hEdtNewLamp,hLblDelLamp,hBtnNewLamp,hBtnDelLamp,hBtnRenLamp,
                    (g_CreatingLamp||g_RenamingLamp||g_DeletingLamp),(g_CreatingLamp||g_RenamingLamp),g_DeletingLamp);
                SetWindowBoundsIfChanged(hInfoLbl,labelX,yInfo,146,rowH);
                SetWindowBoundsIfChanged(hBtnPick,187,yInfo,100,rowH);
                SetTextIfChangedA(hInfoLbl,"Tachometer Area");
            } else {
                layoutPresetRow(yPreset,hCmbLampPreset,hEdtNewLamp,hLblDelLamp,hBtnNewLamp,hBtnDelLamp,hBtnRenLamp,
                    (g_CreatingLamp||g_RenamingLamp||g_DeletingLamp),(g_CreatingLamp||g_RenamingLamp),g_DeletingLamp);
                SetWindowBoundsIfChanged(hInfoLbl,labelX,yInfo,214,rowH);
                SetWindowBoundsIfChanged(hBtnPick,255,yInfo,32,32);
            }
        } else {
            hideLampRow();
        }
        SetWindowBoundsIfChanged(hLblStartArea,labelX,yStartArea,140,rowH);
        SetWindowBoundsIfChanged(hBtnPickStart,187,yStartArea,100,rowH);
        SetTextIfChangedA(hLblKeyHold,"Click Duration (ms)");
        SetTextIfChangedA(hLblStuckTimeout,"Stuck Lamp Wait (ms)");
        SetWindowBoundsIfChanged(hLblKeyHold,labelX,yHold,136,rowH);
        SetWindowBoundsIfChanged(hBtnKeyHoldDn,173,yHold,28,rowH);
        SetWindowBoundsIfChanged(hEdtKeyHold,208,yHold+7,44,18);
        SetWindowBoundsIfChanged(hBtnKeyHoldUp,259,yHold,28,rowH);
        SetWindowBoundsIfChanged(hLblStuckTimeout,labelX,yStuck,136,rowH);
        SetWindowBoundsIfChanged(hBtnStuckDn,173,yStuck,28,rowH);
        SetWindowBoundsIfChanged(hEdtStuckTimeout,208,yStuck+7,44,18);
        SetWindowBoundsIfChanged(hBtnStuckUp,259,yStuck,28,rowH);
        if (gearTab) {
            // Stuck Lamp Wait stays in place in Needle mode (disabled, muted) so nothing ever jumps.
            const bool stuckOn = !g_NeedleMode;
            auto setEnabled = [](HWND h, bool on) {
                if (h && IsWindow(h) && ((IsWindowEnabled(h) != FALSE) != on)) EnableWindow(h, on ? TRUE : FALSE);
            };
            setEnabled(hLblStuckTimeout, stuckOn); setEnabled(hEdtStuckTimeout, stuckOn);
            setEnabled(hBtnStuckDn, stuckOn); setEnabled(hBtnStuckUp, stuckOn);
            for (HWND control : { hLblStuckTimeout, hEdtStuckTimeout, hBtnStuckDn, hBtnStuckUp }) {
                if (control && IsWindow(control))
                    RedrawWindow(control, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
            }
            if (hLblStuckTimeout) {
                RECT labelRc{};
                GetWindowRect(hLblStuckTimeout, &labelRc);
                MapWindowPoints(HWND_DESKTOP, hMainWnd, reinterpret_cast<POINT*>(&labelRc), 2);
                RedrawWindow(hMainWnd, &labelRc, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
                RedrawWindow(hLblStuckTimeout, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
            }
        }

        // ---- General: theme switch and Screenshot Mode
        const bool generalTab = (tab == 2);
        const int yTheme = rowY(0);
        const int yShot = cardTop + UgUi::CardHeight(1) + UgUi::CardGap + UgUi::FirstRowDy;
        SetControlVisible(hLblTheme, generalTab); SetControlVisible(hBtnThemeDark, generalTab); SetControlVisible(hBtnThemeLight, generalTab);
        SetControlVisible(hLblScreenshotMode, generalTab); SetControlVisible(hBtnScreenshotMode, generalTab);
        SetWindowBoundsIfChanged(hLblTheme,labelX,yTheme,120,rowH);
        SetWindowBoundsIfChanged(hBtnThemeDark,167,yTheme+4,58,24);
        SetWindowBoundsIfChanged(hBtnThemeLight,225,yTheme+4,58,24);
        SetWindowBoundsIfChanged(hLblScreenshotMode,labelX,yShot,170,rowH);
        SetWindowBoundsIfChanged(hBtnScreenshotMode,239,yShot+3,48,26);

        int settingsHeight = cardTop + (UgUi::FirstRowDy - 2 + 8 * hkPitch + 12) + UgUi::CardGap; // Hotkeys (compact rhythm)
        if (tab == 1) {
            // Gear tab: 1 card with 6 rows + bottom margin matching side margins
            settingsHeight = cardTop + UgUi::CardHeight(6) + UgUi::CardGap;
        } else if (tab == 2) {
            // General tab: 2 cards (1 row each) + gap + bottom margin matching side margins
            settingsHeight = cardTop + UgUi::CardHeight(1) + UgUi::CardGap + UgUi::CardHeight(1) + UgUi::CardGap;
        }
        if(GearResizePage(settingsHeight) && g_hostWindow)
            SendMessageW(g_hostWindow,HOST_WM_CONTENT_HEIGHT,1,settingsHeight);
        return;
    }

    // Main Gear page: status pill + Needle/Lamp switch, Preset card, Delays card.
    SetControlVisible(hLblScreenshotMode,false);
    SetControlVisible(hBtnScreenshotMode,false);
    for (HWND h : { hBtnTabHotkeys, hBtnTabGear, hBtnTabGeneral, hBtnThemeDark, hBtnThemeLight, hLblStartArea, hLblTheme }) SetControlVisible(h, false);
    SetControlVisible(hLblGearMode,false);
    SetControlVisible(hBtnGearMode,true);
    SetControlVisible(hBtnGearModeNeedle,true);
    SetWindowBoundsIfChanged(hBtnGearModeNeedle,184,4,58,24);         // unified 124x30 switch (58px cells)
    SetWindowBoundsIfChanged(hBtnGearMode,242,4,58,24);
    SetWindowBoundsIfChanged(hStatusLbl,28,4,132,24);
    SetControlVisible(hBtnSettings,false); SetControlVisible(hStatusLbl,true); SetControlVisible(hBtnBack,false);
    SetControlVisible(hLblHide,false); SetControlVisible(hBtnBindHide,false);
    SetControlVisible(hLblRun,false); SetControlVisible(hBtnBind,false);
    SetControlVisible(hLblQuickEdit,false); SetControlVisible(hBtnBindQuickEdit,false);
    SetControlVisible(hLblGearShift,false); SetControlVisible(hBtnBindGearShift,false);
    SetControlVisible(hLblWarmRecord,false); SetControlVisible(hBtnWarmRecord,false);
    SetControlVisible(hLblWarmPlay,false); SetControlVisible(hBtnWarmPlay,false);
    SetControlVisible(hLblClickEngine,false); SetControlVisible(hBtnClickEngine,false);
    SetControlVisible(hInfoLbl,false); SetControlVisible(hBtnPick,false);
    SetControlVisible(hStartInfoLbl,false); SetControlVisible(hBtnPickStart,false); SetControlVisible(hBtnBindSnip,false);
    SetControlVisible(hLblStuckTimeout,false); SetControlVisible(hEdtStuckTimeout,false);
    SetControlVisible(hLblKeyHold,false); SetControlVisible(hEdtKeyHold,false);
    SetControlVisible(hBtnKeyHoldDn,false); SetControlVisible(hBtnKeyHoldUp,false);
    SetControlVisible(hBtnStuckDn,false); SetControlVisible(hBtnStuckUp,false);
    SetControlVisible(hCmbLampPreset,false); SetControlVisible(hEdtNewLamp,false); SetControlVisible(hLblDelLamp,false);
    SetControlVisible(hBtnNewLamp,false); SetControlVisible(hBtnDelLamp,false); SetControlVisible(hBtnRenLamp,false);

    // Preset row of the main page (shared controls for both modes).
    {
        const bool deleting = g_NeedleMode ? g_NeedleDeleting : g_DeletingPreset;
        const bool editing = g_NeedleMode ? (g_NeedleCreating||g_NeedleRenaming) : (g_CreatingPreset||g_RenamingPreset);
        layoutPresetRow(UgUi::PresetRowY,hCmbPreset,hEdtNewPreset,hLblDelPreset,hBtnNewPreset,hBtnDelPreset,hBtnRenPreset,
                        deleting||editing,editing,deleting);
    }

    // Delays card: Start row, one row per gear, then the add/remove row.
    const int firstRowY = UgUi::NextCardTop + UgUi::FirstRowDy;            // 195
    const int gearsY = firstRowY + UgUi::RowH + UgUi::Gap;                 // 235
    const int pitch = UgUi::RowH + UgUi::Gap;                              // 40
    SetWindowBoundsIfChanged(hLblStartDelay,UgUi::InnerX,firstRowY,110,UgUi::RowH);
    SetWindowBoundsIfChanged(hEdtStartDelay,181,firstRowY+7,68,18);
    SetWindowBoundsIfChanged(hStartBtnUp,263,firstRowY,24,15); SetWindowBoundsIfChanged(hStartBtnDn,263,firstRowY+17,24,15);
    SetControlVisible(hLblStartDelay,true); SetControlVisible(hEdtStartDelay,true); SetControlVisible(hStartBtnUp,true); SetControlVisible(hStartBtnDn,true);
    SetTextIfChangedA(hLblStartDelay,"Start (ms)");

    int count=g_NeedleMode ? GetCurrentNeedleGearPreset().gearCount : (int)GetCurrentPreset().gears.size();
    count=std::clamp(count,1,GR_MAX_GEARS);
    for(int i=0;i<GR_MAX_GEARS;++i) {
        const bool show=i<count;
        const int y = gearsY + i*pitch;
        SetWindowBoundsIfChanged(hGearLbl[i],UgUi::InnerX,y,126,UgUi::RowH);
        SetWindowBoundsIfChanged(hGearEdt[i],181,y+7,68,18);
        SetWindowBoundsIfChanged(hGearBtnUp[i],263,y,24,15);
        SetWindowBoundsIfChanged(hGearBtnDn[i],263,y+17,24,15);
        SetControlVisible(hGearLbl[i],show); SetControlVisible(hGearEdt[i],show);
        SetControlVisible(hGearBtnUp[i],show); SetControlVisible(hGearBtnDn[i],show);
        const std::wstring gearLbl = L"Gear " + std::to_wstring(i + 1) + L" -> " + std::to_wstring(i + 2);
        if (SetTextIfChanged(hGearLbl[i], gearLbl)) InvalidateRect(hGearLbl[i], nullptr, FALSE);
    }
    const int btnY = gearsY + count*pitch + 6;
    SetWindowBoundsIfChanged(hBtnAdd,UgUi::InnerX,btnY,88,UgUi::RowH);
    SetWindowBoundsIfChanged(hBtnSub,127,btnY,84,UgUi::RowH);
    SetWindowBoundsIfChanged(hBtnCopyPreset,221,btnY,32,UgUi::RowH);
    SetWindowBoundsIfChanged(hBtnPastePreset,255,btnY,32,UgUi::RowH);
    SetTextIfChangedA(hBtnAdd,"+ Add gear"); SetTextIfChangedA(hBtnSub,"- Remove");
    SetControlVisible(hBtnAdd,true); SetControlVisible(hBtnSub,true);
    SetControlVisible(hBtnCopyPreset,true); SetControlVisible(hBtnPastePreset,true);
    const int winH = btnY + UgUi::RowH + 17 + UgUi::CardGap;               // card bottom padding + page margin
    if(GearResizePage(winH) && g_hostWindow)
        SendMessageW(g_hostWindow,HOST_WM_CONTENT_HEIGHT,1,winH);
}


void InvalidateGearPresetArea(HWND hwnd) {
    RECT rc{ 16, 80, 304, 130 };
    RedrawWindow(hwnd, &rc, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}

void InvalidateGearLampArea(HWND hwnd) {
    RECT rc{ 16, 338, 304, 390 };
    RedrawWindow(hwnd, &rc, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}

void InvalidateGearContentArea(HWND hwnd) {
    RECT rc{ 16, 150, 304, 900 };
    RedrawWindow(hwnd, &rc, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}


static void ApplyNeedleThresholds() {
    NeedleGearPreset& gp=GetCurrentNeedleGearPreset();
    NeedleAreaPreset& ap=GetCurrentNeedleAreaPreset();
    if(hEdtStartDelay) {
        char b[64]{}; GetWindowTextA(hEdtStartDelay,b,sizeof(b)); char* e=nullptr; double v=std::strtod(b,&e);
        if(e!=b && *e=='\0' && std::isfinite(v) && v>=0.0 && v<=60000.0) gp.startDelayMs=v;
    }
    for(int i=0;i<10;++i) if(hGearEdt[i]) {
        char b[64]{}; GetWindowTextA(hGearEdt[i],b,sizeof(b)); char* e=nullptr; double v=std::strtod(b,&e);
        if(e!=b && *e=='\0' && std::isfinite(v) && v>=500.0 && v<=20000.0) gp.thresholds[i]=v;
    }
    if(hEdtKeyHold) {
        char b[128]{}; GetWindowTextA(hEdtKeyHold,b,sizeof(b));
        double minMs=0.0,maxMs=0.0;
        if(TryParseKeyHoldDuration(b,minMs,maxMs)) {
            g_KeyHoldDurationStr=b; g_KeyHoldMinMs=minMs; g_KeyHoldMaxMs=maxMs;
            ap.pressDurationMs=minMs;
            SaveConfig();
        }
    }
    NeedleEngine::SetThresholds(gp.thresholds);
    NeedleEngine::SetStartDelay(gp.startDelayMs);
    NeedleEngine::SetGearCount(gp.gearCount);
    NeedleEngine::g_pressDurationMs=g_KeyHoldMinMs;
    NeedleEngine::SetShiftKey(g_GearShiftHotkey);
    SaveNeedleGearConfig();
}

void UpdateUIValues();

static void SetGearMode(bool needle) {
    if(g_NeedleMode==needle) return;
    g_modeAnimFromNeedle = g_NeedleMode;
    if(g_NeedleMode) ApplyNeedleThresholds();
    g_NeedleMode=needle;
    g_modeAnimStart = GetTickCount64();
    StartGearUiAnimation(hMainWnd);
    WriteGeneralIniSection("Gear", {
        {"RunStopHotkey",std::to_string(g_Hotkey)},
        {"QuikEditHotkey",std::to_string(g_QuickEditHotkey)},
        {"GearShiftHotkey",std::to_string(g_GearShiftHotkey)},
        {"StartSnipHotkey",std::to_string(g_SnipHotkey)},
        {"LastAreaLampPreset",W2S(g_CurrentLampPresetName)},
        {"LastGearLampPreset",W2S(g_CurrentPresetName)},
        {"LastAreaNeedlePreset",W2S(g_CurrentNeedleAreaPresetName)},
        {"LastGearNeedlePreset",W2S(g_CurrentNeedleGearPresetName)},
        {"LastGearMode",needle?"Needle":"Lamp"},
        {"ClickDuration",g_KeyHoldDurationStr},
        {"StuckLampWait",FormatDouble(g_StuckLampTimeoutMs)}
    });
    g_NeedleCreating=g_NeedleRenaming=g_NeedleDeleting=false;
    g_CreatingPreset=g_RenamingPreset=g_DeletingPreset=false;
    g_CreatingLamp=g_RenamingLamp=g_DeletingLamp=false;
    if(needle) {
        g_MacroRunning=false;
        g_CurrentStatus=STATUS_WAITING_LAUNCH;
        g_CurrentGearIndexAtomic.store(0,std::memory_order_relaxed);
        NeedleGearPreset& gp=GetCurrentNeedleGearPreset();
        NeedleAreaPreset& ap=GetCurrentNeedleAreaPreset();
        NeedleEngine::SetThresholds(gp.thresholds);
        NeedleEngine::SetStartDelay(gp.startDelayMs);
        NeedleEngine::SetGearCount(gp.gearCount);
        NeedleEngine::g_pressDurationMs=g_KeyHoldMinMs;
        NeedleEngine::SetShiftKey(g_GearShiftHotkey);
        NeedleEngine::SetStartIndicator(ap.startX,ap.startY,ap.startW,ap.startH,ap.startTemplate);
        if(ap.hasROI) {
            if(!ap.calibrationValid) NeedleEngine::InvalidateCalibration();
            NeedleEngine::ConfigureROI(ap.roiX,ap.roiY);
            if(ap.calibrationValid)
                NeedleEngine::RestoreCalibration(ap.calibrationCx,ap.calibrationCy,ap.calibrationRadius,
                    ap.calibrationZeroAngle,ap.calibrationSweepSpan,ap.calibrationSweepDir,ap.calibrationTickAngles);
        } else NeedleEngine::ResetROI();
        NeedleEngine::StartWorker();
    } else {
        NeedleEngine::StopShifting();
        NeedleEngine::StopWorker();
    }
    UpdateUIValues();
    UpdateStatusText();
    if (hBtnGearMode) EnableWindow(hBtnGearMode, TRUE);
    if (hBtnGearModeNeedle) EnableWindow(hBtnGearModeNeedle, TRUE);
    if (hLblStuckTimeout) RedrawWindow(hLblStuckTimeout, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    if(hBtnGearMode) InvalidateRect(hBtnGearMode,nullptr,FALSE);
    if(hBtnGearModeNeedle) InvalidateRect(hBtnGearModeNeedle,nullptr,FALSE);
    if(hMainWnd) RedrawWindow(hMainWnd,nullptr,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
}

static void UpdateNeedleUI() {
    if (hCmbPreset) {
        std::vector<std::wstring> gearNames;
        for (const auto& p : g_NeedleGearProfiles) gearNames.push_back(p.name);
        std::sort(gearNames.begin(), gearNames.end(), CompareClassPresetsW);
        auto it = std::find(gearNames.begin(), gearNames.end(), g_CurrentNeedleGearPresetName);
        int sel = it == gearNames.end() ? 0 : static_cast<int>(it - gearNames.begin());
        SyncComboItems(hCmbPreset, gearNames, sel);
    }
    if (hCmbLampPreset && g_NeedleMode) {
        std::vector<std::wstring> areaNames;
        for (const auto& p : g_NeedleAreaProfiles) areaNames.push_back(p.name);
        std::sort(areaNames.begin(), areaNames.end(), CompareClassPresetsW);
        auto ait = std::find(areaNames.begin(), areaNames.end(), g_CurrentNeedleAreaPresetName);
        int asel = ait == areaNames.end() ? 0 : static_cast<int>(ait - areaNames.begin());
        SyncComboItems(hCmbLampPreset, areaNames, asel);
    }
    NeedleGearPreset& gp = GetCurrentNeedleGearPreset();
    NeedleAreaPreset& ap = GetCurrentNeedleAreaPreset();
    g_LoadingData = true;
    SetTextIfChangedA(hEdtStartDelay, FormatDouble(gp.startDelayMs));
    for (int i = 0; i < 10; ++i) SetTextIfChangedA(hGearEdt[i], FormatDouble(gp.thresholds[i]));
    SetTextIfChangedA(hEdtKeyHold, g_KeyHoldDurationStr);
    g_LoadingData = false;
    NeedleEngine::SetThresholds(gp.thresholds);
    NeedleEngine::SetStartDelay(gp.startDelayMs);
    NeedleEngine::SetGearCount(gp.gearCount);
    NeedleEngine::g_pressDurationMs = g_KeyHoldMinMs;
    NeedleEngine::SetShiftKey(g_GearShiftHotkey);
    if (hLblGearMode) SetTextIfChangedA(hLblGearMode, "Gear mode");
    if (hInfoLbl) SetTextIfChangedA(hInfoLbl, "Tachometer Area");
    if (hStartInfoLbl) {
        SetTextIfChangedA(hStartInfoLbl, "Select Start Area");
    }
    (void)ap;
    UpdateLayout();
}

void UpdateUIValues();

void UpdateGearRowsLayout() {
    if (g_InSettings || !hMainWnd) return;
    UpdateUIValues();
}


void UpdateUIValues() {
    char buf[128];
    std::vector<std::wstring> names;
    if (g_NeedleMode) {
        for (auto& p : g_NeedleGearProfiles) names.push_back(p.name);
    } else {
        for (auto& p : g_Presets) names.push_back(p.name);
    }
    std::sort(names.begin(), names.end(), CompareClassPresetsW);
    const std::wstring& selectedName = g_NeedleMode ? g_CurrentNeedleGearPresetName : g_CurrentPresetName;
    auto presetIt = std::find(names.begin(), names.end(), selectedName);
    int sel = (presetIt != names.end()) ? static_cast<int>(presetIt - names.begin()) : 0;
    if (presetIt != names.end()) {
        if (g_NeedleMode) g_CurrentNeedleGearPresetName = *presetIt;
        else g_CurrentPresetName = *presetIt;
    }
    SyncComboItems(hCmbPreset, names, sel);

    std::vector<std::wstring> lnames;
    if (g_NeedleMode) {
        for (auto& p : g_NeedleAreaProfiles) lnames.push_back(p.name);
    } else {
        for (auto& p : g_LampPresets) lnames.push_back(p.name);
    }
    std::sort(lnames.begin(), lnames.end(), CompareClassPresetsW);
    const std::wstring& targetAreaName = g_NeedleMode ? g_CurrentNeedleAreaPresetName : g_CurrentLampPresetName;
    auto lampIt = std::find(lnames.begin(), lnames.end(), targetAreaName);
    int selLamp = lampIt == lnames.end() ? 0 : static_cast<int>(lampIt - lnames.begin());
    if (lampIt != lnames.end()) {
        if (g_NeedleMode) g_CurrentNeedleAreaPresetName = *lampIt;
        else g_CurrentLampPresetName = *lampIt;
    }
    SyncComboItems(hCmbLampPreset, lnames, selLamp);

    g_LoadingData = true;
    if (g_NeedleMode) {
        NeedleGearPreset& np=GetCurrentNeedleGearPreset();
        SetTextIfChangedA(hEdtStartDelay,FormatDouble(np.startDelayMs));
        for(int i=0;i<GR_MAX_GEARS;++i) SetTextIfChangedA(hGearEdt[i],FormatDouble(np.thresholds[i]));
        SetTextIfChangedA(hEdtKeyHold,g_KeyHoldDurationStr);
        SetTextIfChangedA(hInfoLbl,"Tachometer Area");
    } else {
        Preset& pr=GetCurrentPreset();
        SetTextIfChangedA(hEdtStartDelay,FormatDouble(pr.startDelayMs));
        for(size_t i=0;i<GR_MAX_GEARS;++i) SetTextIfChangedA(hGearEdt[i],i<pr.gears.size()?FormatDouble(pr.gears[i].delay):"0.015");
        SetTextIfChangedA(hEdtKeyHold,g_KeyHoldDurationStr);
        wsprintfA(buf, "Lamp:  %d,%d,%d  |  %d,%d", GetRValue(g_TargetColor), GetGValue(g_TargetColor), GetBValue(g_TargetColor), g_TargetX, g_TargetY);
        SetTextIfChangedA(hInfoLbl,buf);
    }
    SetTextIfChangedA(hEdtStuckTimeout, FormatDouble(g_StuckLampTimeoutMs));
    g_LoadingData = false;

    SetTextIfChangedA(hLblHide, "Hide / Show");
    SetTextIfChangedA(hBtnBindHide, ClickerModule::g_bindTarget == ClickerModule::BindTarget::GlobalShowHide
        ? "Press..." : W2S(ClickerModule::GetKeyName(ClickerModule::g_hkShowHide)));

    SetTextIfChangedA(hLblRun, "Run / Stop Gear");
    SetTextIfChangedA(hBtnBind, g_Binding ? "Press..." : GetKeyName(g_Hotkey));

    SetTextIfChangedA(hLblQuickEdit, "Quick Edit Gear");
    SetTextIfChangedA(hBtnBindQuickEdit, g_BindingQuickEdit ? "Press..." : GetKeyName(g_QuickEditHotkey));

    SetTextIfChangedA(hLblGearShift, "Gear Shift");
    SetTextIfChangedA(hBtnBindGearShift, g_BindingGearShift ? "Press..." : GetKeyName(g_GearShiftHotkey));

    SetTextIfChangedA(hStartInfoLbl, "Select Start Area");
    SetTextIfChangedA(hBtnBindSnip, g_BindingSnip ? "Press..." : GetKeyName(g_SnipHotkey));

    {
        std::lock_guard<std::recursive_mutex> lock(WarmUpModule::app::g_hotkeyMutex);
        SetTextIfChangedA(hLblWarmRecord, "Record Warm Up");
        SetTextIfChangedA(hLblWarmPlay, "Play Warm Up");
        bool recBinding = WarmUpModule::app::g_listenTarget.load() == WarmUpModule::app::ListenTarget::Record || WarmUpModule::app::g_pendingHotkeyTarget.load() == WarmUpModule::app::ListenTarget::Record;
        bool playBinding = WarmUpModule::app::g_listenTarget.load() == WarmUpModule::app::ListenTarget::Playback || WarmUpModule::app::g_pendingHotkeyTarget.load() == WarmUpModule::app::ListenTarget::Playback;
        SetTextIfChangedA(hBtnWarmRecord, recBinding ? "Press..." : WarmUpModule::app::WideToUtf8(WarmUpModule::app::FormatHotkey(WarmUpModule::app::g_recordHotkey)));
        SetTextIfChangedA(hBtnWarmPlay, playBinding ? "Press..." : WarmUpModule::app::WideToUtf8(WarmUpModule::app::FormatHotkey(WarmUpModule::app::g_playHotkey)));
    }
    SetTextIfChangedA(hLblClickEngine, "Engine Clicker");
    SetTextIfChangedA(hBtnClickEngine, ClickerModule::g_bindTarget == ClickerModule::BindTarget::GlobalEngine
        ? "Press..." : WarmUpModule::app::WideToUtf8(ClickerModule::GetKeyName(ClickerModule::g_hkEngineShared.load(std::memory_order_relaxed))));

    UpdateStatusText();
    if(g_NeedleMode) UpdateNeedleUI();
    else UpdateLayout();
}

void SyncUItoData(bool returnFocusToGame, bool saveToDisk) {
    if (g_LoadingData) return;

    // Click Duration is shared by Lamp and Needle modes. Read it before the
    // Needle-mode early return so a focus change cannot leave the edited text
    // only in the control while the stored value remains unchanged.
    char buf[128]{};
    if (hEdtKeyHold && IsWindow(hEdtKeyHold)) {
        GetWindowTextA(hEdtKeyHold, buf, sizeof(buf));
        double minMs = 0.0, maxMs = 0.0;
        if (TryParseKeyHoldDuration(buf, minMs, maxMs)) {
            g_KeyHoldDurationStr = buf;
            g_KeyHoldMinMs = minMs;
            g_KeyHoldMaxMs = maxMs;
        }
    }

    if (g_NeedleMode) {
        ApplyNeedleThresholds();
        if (saveToDisk) {
            SaveNeedleGearConfig();
            SaveConfig();
            SaveGearTimingSettings();
        }
        if (returnFocusToGame) {
            HWND targetWnd=g_PrevForegroundWnd;
            if(!targetWnd||!IsWindow(targetWnd)||targetWnd==hMainWnd) targetWnd=GetWindow(hMainWnd,GW_HWNDNEXT);
            if(targetWnd&&IsWindow(targetWnd)) SetForegroundWindow(targetWnd);
        }
        return;
    }
    GetWindowTextA(hEdtStuckTimeout, buf, 128);
    {
        char* end = nullptr;
        const double value = std::strtod(buf, &end);
        if (end != buf && *end == '\0' && std::isfinite(value) && value >= 0.0 && value <= 60000.0)
            g_StuckLampTimeoutMs = value;
    }

    Preset& pr = GetCurrentPreset();
    GetWindowTextA(hEdtStartDelay, buf, 128);
    try { 
        double val = std::stod(buf);
        if (std::isfinite(val) && val >= 0.0) pr.startDelayMs = val; 
    } catch (...) {}
    for (size_t i = 0; i < pr.gears.size(); ++i) {
        if (!hGearEdt[i]) continue;
        char gearBuf[128]{};
        GetWindowTextA(hGearEdt[i], gearBuf, sizeof(gearBuf));
        if (gearBuf[0] == '\0') continue;
        char* endPtr = nullptr;
        double val = std::strtod(gearBuf, &endPtr);
        if (endPtr != gearBuf && std::isfinite(val) && val >= 0.0) {
            pr.gears[i].delay = val;
        }
    }

    if (saveToDisk) {
        SaveConfig();
        SaveGearTimingSettings();
    }

    if (returnFocusToGame) {
        HWND targetWnd = g_PrevForegroundWnd;
        if (!targetWnd || !IsWindow(targetWnd) || targetWnd == hMainWnd) {
            targetWnd = GetWindow(hMainWnd, GW_HWNDNEXT);
            while (targetWnd && (!IsWindowVisible(targetWnd) || targetWnd == hMainWnd)) {
                targetWnd = GetWindow(targetWnd, GW_HWNDNEXT);
            }
        }
        if (targetWnd && IsWindow(targetWnd)) {
            SetForegroundWindow(targetWnd);
        }
    }
}

static void DrawGdiplusButtonImpl(LPDRAWITEMSTRUCT lpdis) {
    HDC hdc = lpdis->hDC;
    RECT rc = lpdis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    bool isPressed = (lpdis->itemState & ODS_SELECTED);
    if (lpdis->hwndItem == g_HeldArrowWnd) {
        isPressed = true;
    }
    bool isHovered = (g_HoveredBtn == lpdis->hwndItem);

    bool isBack = (lpdis->hwndItem == hBtnBack);
    bool isIconOnly = (lpdis->hwndItem == hBtnClose || lpdis->hwndItem == hBtnMinimize);
    // In Needle mode the visible "Tachometer Area" control reuses hBtnPick.
    // Treat that shared control as an area selector only in Needle mode;
    // in Lamp mode the same hBtnPick must remain the eyedropper.
    const bool isNeedleTachArea = (lpdis->CtlID == GR_ID_BTN_NEEDLE_ROI ||
                                   (hBtnNeedleROI && lpdis->hwndItem == hBtnNeedleROI) ||
                                   (g_NeedleMode && (lpdis->CtlID == GR_ID_BTN_PICK ||
                                                    (hBtnPick && lpdis->hwndItem == hBtnPick))));
    const bool isDropper = (lpdis->hwndItem == hBtnPick && !isNeedleTachArea);
    const bool isAreaSelect = isNeedleTachArea || lpdis->CtlID == GR_ID_BTN_PICK_START ||
                              lpdis->CtlID == GR_ID_BTN_NEEDLE_START ||
                              lpdis->hwndItem == hBtnPickStart || lpdis->hwndItem == hBtnNeedleStart;
    bool isArrowUp = (lpdis->CtlID == GR_ID_START_UP || (lpdis->CtlID >= GR_ID_GEAR_UP_BASE && lpdis->CtlID < GR_ID_GEAR_UP_BASE + GR_MAX_GEARS) || (lpdis->CtlID >= GR_ID_NEEDLE_UP_BASE && lpdis->CtlID < GR_ID_NEEDLE_UP_BASE + 10));
    bool isArrowDn = (lpdis->CtlID == GR_ID_START_DN || (lpdis->CtlID >= GR_ID_GEAR_DN_BASE && lpdis->CtlID < GR_ID_GEAR_DN_BASE + GR_MAX_GEARS) || (lpdis->CtlID >= GR_ID_NEEDLE_DN_BASE && lpdis->CtlID < GR_ID_NEEDLE_DN_BASE + 10));
    bool isArrow = isArrowUp || isArrowDn;

    {
        Gdiplus::Graphics g(hdc);
        const bool onFieldSurface = (lpdis->hwndItem == hBtnGearMode || lpdis->hwndItem == hBtnGearModeNeedle);
        const COLORREF surface = onFieldSurface ? UG_CLR_FIELD : UG_CLR_CARD;
        Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(surface), GetGValue(surface), GetBValue(surface)));
        g.FillRectangle(&bgBrush, 0, 0, w, h);
    }

    if (isArrow) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        Gdiplus::Color arrowColor = (lpdis->itemState & ODS_DISABLED) ? g_ugTheme.dimC :
            (isPressed ? g_ugTheme.icon[2] :
            (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]));
        UgDrawChevronIcon(g, (float)w, (float)h, isArrowUp, arrowColor);
        return;
    }

    if (isIconOnly) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Color iconColor = isPressed ? g_ugTheme.icon[2] :
            (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);

        Gdiplus::Pen iconPen(iconColor, 2.0f);
        iconPen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        iconPen.SetLineJoin(Gdiplus::LineJoinRound);
        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        if (lpdis->hwndItem == hBtnMinimize) {
            g.DrawLine(&iconPen, cx - 4.5f, cy, cx + 4.5f, cy);
        } else {
            g.DrawLine(&iconPen, cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f);
            g.DrawLine(&iconPen, cx - 4.0f, cy + 4.0f, cx + 4.0f, cy - 4.0f);
        }
        return;
    }

    // Segmented switches: Needle/Lamp, the Settings tabs and Dark/Light. The cells of one switch touch
    // each other and every cell draws its own slice of ONE moving highlight, so there is no seam. The
    // visible shapes keep 4 px to the container border and 4 px to each other.
    {
        HWND cells[3] = { nullptr, nullptr, nullptr };
        int n = 0, active = 0, animFrom = 0;
        ULONGLONG animStart = 0, animMs = 1;
        HWND item = lpdis->hwndItem;
        if (item == hBtnGearModeNeedle || item == hBtnGearMode) {
            cells[0] = hBtnGearModeNeedle; cells[1] = hBtnGearMode; n = 2;
            active = g_NeedleMode ? 0 : 1; animFrom = g_modeAnimFromNeedle ? 0 : 1;
            animStart = g_modeAnimStart; animMs = GR_MODE_ANIMATION_MS;
        } else if (item == hBtnTabHotkeys || item == hBtnTabGear || item == hBtnTabGeneral) {
            cells[0] = hBtnTabHotkeys; cells[1] = hBtnTabGear; cells[2] = hBtnTabGeneral; n = 3;
            active = std::clamp(g_SettingsTab, 0, 2); animFrom = g_tabAnimFrom;
            animStart = g_tabAnimStart; animMs = GR_TAB_ANIMATION_MS;
        } else if (item == hBtnThemeDark || item == hBtnThemeLight) {
            cells[0] = hBtnThemeDark; cells[1] = hBtnThemeLight; n = 2;
            active = g_ugTheme.dark ? 0 : 1; animFrom = g_themeAnimFrom;
            animStart = g_themeAnimStart; animMs = GR_THEME_ANIMATION_MS;
        }
        if (n > 0) {
            int idx = 0;
            RECT rc[3]{};
            for (int k = 0; k < n; ++k) {
                if (cells[k] == item) idx = k;
                GetWindowRect(cells[k], &rc[k]);
                MapWindowPoints(HWND_DESKTOP, hMainWnd, reinterpret_cast<POINT*>(&rc[k]), 2);
            }
            const float shapeW = static_cast<float>(rc[0].right - rc[0].left) - 3.0f;
            const float shapeH = static_cast<float>(h) - 2.0f;
            float shapeX[3] = { 0, 0, 0 };
            for (int k = 0; k < n; ++k) shapeX[k] = static_cast<float>(rc[k].left) + (k == 0 ? 1.0f : 2.0f);
            const float ownX = shapeX[idx] - static_cast<float>(rc[idx].left);
            const float rawT = animStart ? std::clamp(static_cast<float>(GetTickCount64() - animStart) / static_cast<float>(animMs), 0.0f, 1.0f) : 1.0f;
            const float t = UgLiquidEase(rawT);
            const float distScale = std::min(1.45f, 0.85f + 0.35f * std::abs(active - animFrom));
            const float stretch = animStart ? UgLiquidStretch(rawT, 13.0f * distScale) : 0.0f;
            const float squashY = animStart ? UgLiquidStretch(rawT, 2.3f) : 0.0f;
            const int safeFrom = std::clamp(animFrom, 0, n - 1);
            const int safeTo   = std::clamp(active, 0, n - 1);
            const float pillX = (animStart
                ? (shapeX[safeFrom] + (shapeX[safeTo] - shapeX[safeFrom]) * t)
                : shapeX[safeTo]) - stretch * 0.5f;
            const float pillW = shapeW + stretch;
            // Clamp against outer track walls so overshoot squishes smoothly without clipping rounded corners
            const float minWallX = shapeX[0];
            const float maxWallX = shapeX[n - 1] + shapeW;
            const float clampedL = std::max(minWallX, pillX);
            const float clampedR = std::min(maxWallX, pillX + pillW);
            const float drawW = std::max(14.0f, clampedR - clampedL);
            const float pillLocalX = clampedL - static_cast<float>(rc[idx].left);
            const float pillH = std::max(12.0f, shapeH - squashY * 2.0f);
            const float pillY = 1.0f + squashY;
            const bool thisIsActive = (idx == active);

            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
            {
                Gdiplus::SolidBrush surface(g_ugTheme.fieldC);
                g.FillRectangle(&surface, 0, 0, w, h);
                if (!thisIsActive && (isHovered || isPressed)) {
                    std::unique_ptr<Gdiplus::GraphicsPath> ownShape(UgRoundPath(ownX, 1.0f, shapeW, shapeH, 6.0f));
                    Gdiplus::SolidBrush hover(g_ugTheme.hoverTint);
                    g.FillPath(&hover, ownShape.get());
                }
                std::unique_ptr<Gdiplus::GraphicsPath> pill(UgRoundPath(pillLocalX, pillY, drawW, pillH, 6.0f));
                UgFillSoft(g, pill.get());

                // Caption: centred on the visible shape; its colour follows how much of the shape the highlight covers.
                const float l = std::max(pillLocalX, ownX), r = std::min(pillLocalX + drawW, ownX + shapeW);
                const float cover = std::clamp(std::max(0.0f, r - l) / shapeW, 0.0f, 1.0f);
                wchar_t label[16]{};
                GetWindowTextW(item, label, 16);
                Gdiplus::Font font(L"Segoe UI", 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                const Gdiplus::Color idle = isHovered ? g_ugTheme.textC : g_ugTheme.mutedC;
                Gdiplus::SolidBrush tb(UgLerpColor(idle, g_ugTheme.textC, cover));
                Gdiplus::StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(label, -1, &font, Gdiplus::RectF(ownX, 0.0f, shapeW, static_cast<float>(h)), &sf, &tb);
            }
            return;
        }
    }

    float radius = (h >= 28) ? 8.0f : ((h <= 18) ? 3.0f : 5.0f);
    {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        Gdiplus::GraphicsPath* path = CreateRoundRectPath(1.0f, 1.0f, (float)w - 2.0f, (float)h - 2.0f, radius);

        const bool isGearModeTab = (lpdis->hwndItem == hBtnGearMode || lpdis->hwndItem == hBtnGearModeNeedle);
        const bool isActiveModeButton =
            (lpdis->hwndItem == hBtnGearMode && !g_NeedleMode) ||
            (lpdis->hwndItem == hBtnGearModeNeedle && g_NeedleMode);
        if (isGearModeTab) {
            // Keep the original segmented track and rounded thumb. The two child
            // buttons touch edge-to-edge; each paints its clipped portion of one
            // shared moving thumb, preventing a dark seam between the segments.
            const float t = GearUiAnimationProgress(g_modeAnimStart, GR_MODE_ANIMATION_MS);
            const float from = g_modeAnimFromNeedle ? 0.0f : 1.0f; // Needle is left
            const float to = g_NeedleMode ? 0.0f : 1.0f;
            const float pos = g_modeAnimStart ? (from + (to - from) * t) : to;
            RECT needleWr{}, lampWr{};
            GetWindowRect(hBtnGearModeNeedle, &needleWr);
            GetWindowRect(hBtnGearMode, &lampWr);
            POINT needlePt{needleWr.left, needleWr.top};
            POINT lampPt{lampWr.left, lampWr.top};
            ScreenToClient(GetParent(hBtnGearModeNeedle), &needlePt);
            ScreenToClient(GetParent(hBtnGearMode), &lampPt);
            const float indicatorX = static_cast<float>(needlePt.x) +
                (static_cast<float>(lampPt.x) - static_cast<float>(needlePt.x)) * pos;
            RECT selfWr{}; GetWindowRect(lpdis->hwndItem, &selfWr);
            POINT selfPt{selfWr.left, selfWr.top}; ScreenToClient(GetParent(lpdis->hwndItem), &selfPt);
            const float localX = indicatorX - static_cast<float>(selfPt.x);
            // Same silhouette as the hovered button: a symmetric rounded
            // rectangle, not a capsule. The 1 px inset and 5 px radius match
            // the normal hover path above exactly.
            std::unique_ptr<Gdiplus::GraphicsPath> indicator(
                CreateRoundRectPath(localX + 1.0f, 1.0f, static_cast<float>(w) - 2.0f, 22.0f, radius));
            Gdiplus::SolidBrush active(g_ugTheme.soft);
            g.FillPath(&active, indicator.get());
            if (!isActiveModeButton && (isHovered || isPressed)) {
                Gdiplus::SolidBrush hover(g_ugTheme.hoverTint);
                g.FillPath(&hover, path);
            }
        } else {
            const bool isBindBtn =
                (lpdis->hwndItem == hBtnBindHide || lpdis->hwndItem == hBtnBind ||
                 lpdis->hwndItem == hBtnBindQuickEdit || lpdis->hwndItem == hBtnBindGearShift ||
                 lpdis->hwndItem == hBtnBindSnip || lpdis->hwndItem == hBtnWarmRecord ||
                 lpdis->hwndItem == hBtnWarmPlay || lpdis->hwndItem == hBtnClickEngine);
            const bool isGhostIcon =
                (lpdis->hwndItem == hBtnNewPreset  || lpdis->hwndItem == hBtnDelPreset  || lpdis->hwndItem == hBtnRenPreset ||
                 lpdis->hwndItem == hBtnNewLamp    || lpdis->hwndItem == hBtnDelLamp    || lpdis->hwndItem == hBtnRenLamp   ||
                 lpdis->hwndItem == hBtnKeyHoldDn  || lpdis->hwndItem == hBtnKeyHoldUp  ||
                 lpdis->hwndItem == hBtnStuckDn    || lpdis->hwndItem == hBtnStuckUp    ||
                 lpdis->hwndItem == hBtnCopyPreset || lpdis->hwndItem == hBtnPastePreset || isDropper);
            UgDrawMatteButton(g, 0.0f, 0.0f, (float)w, (float)h, isBindBtn ? 7.0f : radius, isHovered, isPressed,
                              (lpdis->itemState & ODS_DISABLED) != 0, isGhostIcon, isBindBtn);
        }
        delete path;
    }

    SetBkMode(hdc, TRANSPARENT);
    const bool isGearModeTabText = (lpdis->hwndItem == hBtnGearMode || lpdis->hwndItem == hBtnGearModeNeedle);
    const bool isGearModeTabActive = (lpdis->hwndItem == hBtnGearMode && !g_NeedleMode) ||
                                     (lpdis->hwndItem == hBtnGearModeNeedle && g_NeedleMode);
    const bool isQuietBindText =
        (lpdis->hwndItem == hBtnBindHide || lpdis->hwndItem == hBtnBind ||
         lpdis->hwndItem == hBtnBindQuickEdit || lpdis->hwndItem == hBtnBindGearShift ||
         lpdis->hwndItem == hBtnBindSnip || lpdis->hwndItem == hBtnWarmRecord ||
         lpdis->hwndItem == hBtnWarmPlay || lpdis->hwndItem == hBtnClickEngine);
    SetTextColor(hdc, (lpdis->itemState & ODS_DISABLED) ? g_ugTheme.dim :
        ((isGearModeTabText && !isGearModeTabActive && !isHovered) || (isQuietBindText && !isHovered && !isPressed) ? g_ugTheme.muted :
         (isHovered ? g_ugTheme.textStrong : CLR_BTN_TEXT)));

    // Определяем режим отображения кнопок (✓ или ✕)
    bool isPresetAction = (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset || (g_NeedleMode && !g_InSettings && (g_NeedleCreating || g_NeedleRenaming || g_NeedleDeleting)));
    bool isLampAction   = (g_CreatingLamp || g_RenamingLamp || g_DeletingLamp || (g_NeedleMode && g_InSettings && (g_NeedleCreating || g_NeedleRenaming || g_NeedleDeleting)));

    bool drawCheckmark = (isPresetAction && lpdis->hwndItem == hBtnRenPreset) ||
                         (isLampAction && lpdis->hwndItem == hBtnRenLamp);
    bool drawCross     = (isPresetAction && lpdis->hwndItem == hBtnNewPreset) ||
                         (isLampAction && lpdis->hwndItem == hBtnNewLamp);

    if (drawCheckmark) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        Gdiplus::Pen pen(col, 1.50f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        g.DrawLine(&pen, cx - 4.8f, cy + 0.2f, cx - 1.4f, cy + 3.8f);
        g.DrawLine(&pen, cx - 1.4f, cy + 3.8f, cx + 5.0f, cy - 4.0f);
        return;
    } else if (drawCross) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        Gdiplus::Pen pen(col, 1.50f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        float sz = 4.4f;
        g.DrawLine(&pen, cx - sz, cy - sz, cx + sz, cy + sz);
        g.DrawLine(&pen, cx - sz, cy + sz, cx + sz, cy - sz);
        return;
    }

    if (isAreaSelect) {
        // Crop-area glyph: a square with all four sides open at the corners.
        // Used by Lamp Start, Needle Start and Tachometer Area. The Lamp
        // target-color button remains the separate eyedropper glyph.
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        Gdiplus::Color iconColor = isPressed ? g_ugTheme.icon[2] :
            (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);
        Gdiplus::Pen pen(iconColor, 1.9f);
        pen.SetLineCap(Gdiplus::LineCapSquare, Gdiplus::LineCapSquare, Gdiplus::DashCapFlat);
        const bool wideAreaButton = (w >= 72);
        float cx = (float)w * 0.5f;
        float textLeft = 0.0f;
        int textWidth = 0;
        if (wideAreaButton) {
            HFONT measureFont = hFont;
            HGDIOBJ oldMeasureFont = SelectObject(hdc, measureFont);
            SIZE measured{};
            GetTextExtentPoint32W(hdc, L"Select area", 11, &measured);
            SelectObject(hdc, oldMeasureFont);
            textWidth = measured.cx;
            constexpr float textIconGap = 8.0f;
            constexpr float iconWidth = 14.0f;
            const float groupWidth = static_cast<float>(textWidth) + textIconGap + iconWidth;
            textLeft = (static_cast<float>(w) - groupWidth) * 0.5f;
            cx = textLeft + static_cast<float>(textWidth) + textIconGap + iconWidth * 0.5f;
        }
        const float cy=(float)h*0.5f;
        const float half=7.0f, gap=3.0f;
        // Top-left, top-right, bottom-left, bottom-right crop corners.
        g.DrawLine(&pen,cx-half,cy-half,cx-half+gap,cy-half);
        g.DrawLine(&pen,cx-half,cy-half,cx-half,cy-half+gap);
        g.DrawLine(&pen,cx+half-gap,cy-half,cx+half,cy-half);
        g.DrawLine(&pen,cx+half,cy-half,cx+half,cy-half+gap);
        g.DrawLine(&pen,cx-half,cy+half-gap,cx-half,cy+half);
        g.DrawLine(&pen,cx-half,cy+half,cx-half+gap,cy+half);
        g.DrawLine(&pen,cx+half-gap,cy+half,cx+half,cy+half);
        g.DrawLine(&pen,cx+half,cy+half-gap,cx+half,cy+half);
        if (wideAreaButton) {
            HFONT areaOldFont = (HFONT)SelectObject(hdc, hFont);
            RECT areaTextRc{ static_cast<LONG>(std::lround(textLeft)), 0,
                static_cast<LONG>(std::lround(textLeft)) + textWidth + 1, h };
            DrawTextW(hdc, L"Select area", -1, &areaTextRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, areaOldFont);
        }
        return;
    }

    const bool isTrashBtn = (!isPresetAction && lpdis->hwndItem == hBtnDelPreset) ||
                            (!isLampAction   && lpdis->hwndItem == hBtnDelLamp);
    const bool isPlusBtn  = (!isPresetAction && lpdis->hwndItem == hBtnNewPreset) ||
                            (!isLampAction   && lpdis->hwndItem == hBtnNewLamp)   ||
                            lpdis->hwndItem == hBtnKeyHoldUp || lpdis->hwndItem == hBtnStuckUp;
    const bool isMinusBtn = lpdis->hwndItem == hBtnKeyHoldDn || lpdis->hwndItem == hBtnStuckDn;
    const bool isPencilBtn = (!isPresetAction && lpdis->hwndItem == hBtnRenPreset) ||
                             (!isLampAction   && lpdis->hwndItem == hBtnRenLamp);

    const bool isCopyBtn  = (lpdis->hwndItem == hBtnCopyPreset);
    const bool isPasteBtn = (lpdis->hwndItem == hBtnPastePreset);
    if (isCopyBtn || isPasteBtn) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        const ULONGLONG now = GetTickCount64();
        const bool showOk = (isCopyBtn && now < g_copyFeedbackUntilMs) || (isPasteBtn && now < g_pasteFeedbackUntilMs);
        if (showOk) {
            Gdiplus::Pen pen(UgColor(g_ugTheme.ok), 1.65f);
            pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            const float cx = (float)w * 0.5f, cy = (float)h * 0.5f;
            g.DrawLine(&pen, cx - 4.5f, cy + 0.2f, cx - 1.3f, cy + 3.6f);
            g.DrawLine(&pen, cx - 1.3f, cy + 3.6f, cx + 4.8f, cy - 3.8f);
            return;
        }
        Gdiplus::Color icCol = isPressed ? g_ugTheme.icon[2] : (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);
        if (isCopyBtn) UgDrawCopyIcon(g, (float)w, (float)h, icCol);
        else           UgDrawPasteIcon(g, (float)w, (float)h, icCol);
        return;
    }

    if (isTrashBtn || isPlusBtn || isMinusBtn || isPencilBtn) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        const bool isDis = (lpdis->itemState & ODS_DISABLED) != 0;
        Gdiplus::Color icCol = isDis ? g_ugTheme.dimC :
            (isTrashBtn && isHovered ? UgColor(g_ugTheme.danger) :
            (isPressed ? g_ugTheme.icon[2] : (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0])));
        if (isTrashBtn)       UgDrawTrashIcon(g, (float)w, (float)h, icCol);
        else if (isPlusBtn)   UgDrawPlusIcon(g, (float)w, (float)h, icCol);
        else if (isMinusBtn)  UgDrawMinusIcon(g, (float)w, (float)h, icCol);
        else                  UgDrawPencilIcon(g, (float)w, (float)h, icCol);
        return;
    }

    if (lpdis->hwndItem == hBtnSettings) {
        HFONT oldFont = (HFONT)SelectObject(hdc, hIconFont);
        DrawTextW(hdc, L"\xE713", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
    } else if (isDropper) {
        HFONT oldFont = (HFONT)SelectObject(hdc, hIconFont);
        DrawTextW(hdc, L"\xEF3C", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
    } else if (isBack) {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        Gdiplus::Color arrowColor = isPressed ? g_ugTheme.icon[2] :
            (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);
        Gdiplus::Pen arrowPen(arrowColor, 2.0f);
        arrowPen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        arrowPen.SetLineJoin(Gdiplus::LineJoinRound);
        float cx = 15.0f;
        float cy = (float)h / 2.0f;
        Gdiplus::GraphicsPath arrowPath;
        arrowPath.AddLine(cx + 2.4f, cy - 4.8f, cx - 2.4f, cy);
        arrowPath.AddLine(cx - 2.4f, cy, cx + 2.4f, cy + 4.8f);
        g.DrawPath(&arrowPen, &arrowPath);
    } else {
        wchar_t btnText[128] = { 0 };
        GetWindowTextW(lpdis->hwndItem, btnText, 128);
        HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
        DrawTextW(hdc, btnText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
    }
}

// Renders the button into an off-screen bitmap and copies the finished image to
// the screen in one BitBlt. Drawing straight onto the window DC showed the
// intermediate "background filled, glyph not yet drawn" state as flicker.
void DrawGdiplusButton(LPDRAWITEMSTRUCT lpdis) {
    const int w = lpdis->rcItem.right - lpdis->rcItem.left;
    const int h = lpdis->rcItem.bottom - lpdis->rcItem.top;
    if (w <= 0 || h <= 0) return;

    HDC memDC = CreateCompatibleDC(lpdis->hDC);
    HBITMAP memBmp = memDC ? CreateCompatibleBitmap(lpdis->hDC, w, h) : nullptr;
    if (!memDC || !memBmp) {
        if (memBmp) DeleteObject(memBmp);
        if (memDC) DeleteDC(memDC);
        DrawGdiplusButtonImpl(lpdis);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    DRAWITEMSTRUCT local = *lpdis;
    local.hDC = memDC;
    local.rcItem = RECT{ 0, 0, w, h };
    DrawGdiplusButtonImpl(&local);

    BitBlt(lpdis->hDC, lpdis->rcItem.left, lpdis->rcItem.top, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case GR_WM_START_SNIP: {
        if (wParam == 1) OpenNeedlePreview();
        else StartSnippingOverlay();
        return 0;
    }
    case WM_NCCALCSIZE: {
        if (wParam == TRUE) return 0;
        break;
    }
    case WM_ERASEBKGND: {
        return 1;
    }
    case WM_KEYDOWN: {
        if (wParam == VK_RETURN) {
            SyncUItoData(true, true);
            return 0;
        }
        break;
    }
    case WM_TIMER: {
        if (wParam == GR_TIMER_UI_ANIMATION) {
            const ULONGLONG now = GetTickCount64();
            const bool modeDone = !g_modeAnimStart || now - g_modeAnimStart >= GR_MODE_ANIMATION_MS;
            const bool shotDone = !g_screenshotAnimStart || now - g_screenshotAnimStart >= GR_SCREENSHOT_ANIMATION_MS;
            const bool tabDone = !g_tabAnimStart || now - g_tabAnimStart >= GR_TAB_ANIMATION_MS;
            const bool themeDone = !g_themeAnimStart || now - g_themeAnimStart >= GR_THEME_ANIMATION_MS;
            if (modeDone && shotDone && tabDone && themeDone) {
                g_modeAnimStart = 0;
                g_screenshotAnimStart = 0;
                g_tabAnimStart = 0;
                g_themeAnimStart = 0;
                KillTimer(hWnd, GR_TIMER_UI_ANIMATION);
            }
            HWND animated[8] = { hBtnGearModeNeedle, hBtnGearMode, hBtnScreenshotMode, hBtnTabHotkeys, hBtnTabGear, hBtnTabGeneral, hBtnThemeDark, hBtnThemeLight };
            for (HWND b : animated) if (b && IsWindowVisible(b)) InvalidateRect(b, nullptr, FALSE);
            for (HWND b : animated) if (b && IsWindowVisible(b)) UpdateWindow(b);   // same tick: no half-updated frame
            return 0;
        }
        if (wParam == GR_TIMER_CLIP_FEEDBACK) {
            KillTimer(hWnd, GR_TIMER_CLIP_FEEDBACK);
            if (hBtnCopyPreset)  InvalidateRect(hBtnCopyPreset, nullptr, FALSE);
            if (hBtnPastePreset) InvalidateRect(hBtnPastePreset, nullptr, FALSE);
            return 0;
        }
        if (wParam == 1999) {
            if (g_NeedleMode) UpdateStatusText();
            return 0;
        }
        if (wParam == GR_TIMER_ARROW_REPEAT) {
            if (g_HeldArrowWnd && IsWindow(g_HeldArrowWnd)) {
                g_HeldRepeatTicks++;
                ApplyArrowStep(g_HeldArrowId, g_HeldRepeatTicks);

                int nextInterval = 100;
                if (g_HeldRepeatTicks > 25) nextInterval = 25;
                else if (g_HeldRepeatTicks > 12) nextInterval = 50;

                SetTimer(hWnd, GR_TIMER_ARROW_REPEAT, nextInterval, NULL);
            } else {
                StopArrowHold();
            }
            return 0;
        }
        break;
    }
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcA(hWnd, msg, wParam, lParam);
        if (hit == HTLEFT || hit == HTRIGHT || hit == HTTOP || hit == HTBOTTOM ||
            hit == HTTOPLEFT || hit == HTTOPRIGHT || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) {
            return HTCLIENT;
        }
        return hit;
    }
    case WM_CREATE: {
        timeBeginPeriod(1);
        // Child EDIT controls can emit EN_CHANGE as soon as they are created.
        // Do not let their placeholder text overwrite settings loaded from General.ini.
        g_InitializingGearControls = true;
        hBgBrush = CreateSolidBrush(CLR_BG);
        hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
        hCardBrush = CreateSolidBrush(UG_CLR_CARD);

        hFont = CreateFontA(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        hBoldFont = CreateFontA(15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        hSmallFont = CreateFontA(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        hIconFont = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe MDL2 Assets");
        // Dedicated, slightly larger type for the displayed active hotkeys.
        hHotkeyFont = CreateFontW(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

        hBtnSettings = CreateWindowW(L"BUTTON", L"\xE713", WS_CHILD | BS_OWNERDRAW, 20, 16, 28, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_SETTINGS, NULL, NULL);
        hBtnMinimize = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW, 206, 16, 28, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_MINIMIZE, NULL, NULL);
        hBtnClose = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | BS_OWNERDRAW, 236, 16, 28, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_CLOSE, NULL, NULL);

        hStatusLbl = CreateWindowA("STATIC", "WAITING LAUNCH", WS_CHILD | SS_CENTER | SS_CENTERIMAGE, 28, 4, 132, 24, hWnd, NULL, NULL, NULL);

        hCmbPreset = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 20, 55, 154, 180, hWnd, (HMENU)(UINT_PTR)GR_ID_CMB_PRESET, NULL, NULL);
        SendMessageW(hCmbPreset, CB_SETITEMHEIGHT, (WPARAM)-1, 26);
        SendMessageW(hCmbPreset, CB_SETDROPPEDWIDTH, 190, 0);   // the list opens wider than the field, to the right
        g_OldComboProc = (WNDPROC)SetWindowLongPtrA(hCmbPreset, GWLP_WNDPROC, (LONG_PTR)ComboSubclassProc);
        
        hEdtNewPreset = CreateWindowW(L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 23, 59, 148, 18, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_NEW_PRESET, NULL, NULL);
        SendMessageW(hEdtNewPreset, WM_SETFONT, (WPARAM)hFont, FALSE);
        g_OldEditProc = (WNDPROC)SetWindowLongPtrA(hEdtNewPreset, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        hLblDelPreset = CreateWindowW(L"STATIC", L"Delete Preset?", WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_ENDELLIPSIS, 20, 55, 154, 26, hWnd, NULL, NULL, NULL);

        hBtnNewPreset = CreateWindowW(L"BUTTON", L"+", WS_CHILD | BS_OWNERDRAW, 178, 55, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_NEW_PRESET, NULL, NULL);
        hBtnDelPreset = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW, 207, 55, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_DEL_PRESET, NULL, NULL);
        hBtnRenPreset = CreateWindowW(L"BUTTON", L"\x270E", WS_CHILD | BS_OWNERDRAW, 236, 55, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_REN_PRESET, NULL, NULL);

        hLblStartDelay = CreateWindowA("STATIC", "Start (ms)", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 26, 87, 57, 25, hWnd, NULL, NULL, NULL);
        hEdtStartDelay = CreateWindowA("EDIT", "0", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 89, 91, 69, 17, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_START_DELAY, NULL, NULL);
        SetWindowLongPtrA(hEdtStartDelay, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
        hStartBtnUp = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 164, 88, 20, 11, hWnd, (HMENU)(UINT_PTR)GR_ID_START_UP, NULL, NULL);
        hStartBtnDn = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 164, 100, 20, 11, hWnd, (HMENU)(UINT_PTR)GR_ID_START_DN, NULL, NULL);

        for (int i = 0; i < GR_MAX_GEARS; ++i) {
            hGearLbl[i] = CreateWindowW(L"STATIC", (L"Gear " + std::to_wstring(i + 1) + L" -> " + std::to_wstring(i + 2)).c_str(), WS_CHILD | SS_OWNERDRAW, 0, 0, 126, 32, hWnd, NULL, NULL, NULL);
            hGearEdt[i] = CreateWindowA("EDIT", "", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 89, 134 + i * 35, 69, 17, hWnd, (HMENU)(UINT_PTR)(GR_ID_GEAR_EDT_BASE + i), NULL, NULL);
            SetWindowLongPtrA(hGearEdt[i], GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
            hGearBtnUp[i] = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 0, 0, 20, 11, hWnd, (HMENU)(UINT_PTR)(GR_ID_GEAR_UP_BASE + i), NULL, NULL);
            hGearBtnDn[i] = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 0, 0, 20, 11, hWnd, (HMENU)(UINT_PTR)(GR_ID_GEAR_DN_BASE + i), NULL, NULL);
        }

        hBtnAdd = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 32, 30, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_ADD_GEAR, NULL, NULL);
        hBtnSub = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 32, 30, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_SUB_GEAR, NULL, NULL);
        hBtnCopyPreset = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 0, 0, 32, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_COPY_PRESET, NULL, NULL);
        hBtnPastePreset = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 0, 0, 32, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_PASTE_PRESET, NULL, NULL);

        hBtnBack = CreateWindowA("BUTTON", "", WS_CHILD | BS_OWNERDRAW, 20, 16, 30, 30, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BACK, NULL, NULL);

        hLblHide = CreateWindowA("STATIC", "Hide / Show", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 48, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnBindHide = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 202, 48, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BIND_HIDE, NULL, NULL);
        
        hLblRun = CreateWindowA("STATIC", "Run / Stop", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 200, 160, 30, hWnd, NULL, NULL, NULL);
        hBtnBind = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 202, 200, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BIND, NULL, NULL);

        hLblQuickEdit = CreateWindowA("STATIC", "Quick Edit", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 232, 160, 30, hWnd, NULL, NULL, NULL);
        hBtnBindQuickEdit = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 202, 232, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BIND_QUICK_EDIT, NULL, NULL);
        hLblGearShift = CreateWindowA("STATIC", "Gear Shift [D]", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 264, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnBindGearShift = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 202, 264, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BIND_GEAR_SHIFT, NULL, NULL);

        hCmbLampPreset = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 20, 182, 154, 180, hWnd, (HMENU)(UINT_PTR)GR_ID_CMB_LAMP_PRESET, NULL, NULL);
        SendMessageW(hCmbLampPreset, CB_SETITEMHEIGHT, (WPARAM)-1, 26);
        SendMessageW(hCmbLampPreset, CB_SETDROPPEDWIDTH, 190, 0);   // the list opens wider than the field, to the right
        SetWindowLongPtrA(hCmbLampPreset, GWLP_WNDPROC, (LONG_PTR)ComboSubclassProc);

        hEdtNewLamp = CreateWindowW(L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 23, 188, 148, 18, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_NEW_LAMP, NULL, NULL);
        SendMessageW(hEdtNewLamp, WM_SETFONT, (WPARAM)hFont, FALSE);
        SetWindowLongPtrA(hEdtNewLamp, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        hLblDelLamp = CreateWindowW(L"STATIC", L"Delete Profile?", WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_ENDELLIPSIS, 20, 182, 154, 26, hWnd, NULL, NULL, NULL);

        hBtnNewLamp = CreateWindowW(L"BUTTON", L"+", WS_CHILD | BS_OWNERDRAW, 178, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_NEW_LAMP, NULL, NULL);
        hBtnDelLamp = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW, 207, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_DEL_LAMP, NULL, NULL);
        hBtnRenLamp = CreateWindowW(L"BUTTON", L"\x270E", WS_CHILD | BS_OWNERDRAW, 236, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_REN_LAMP, NULL, NULL);

        hInfoLbl = CreateWindowA("STATIC", "Lamp:", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 252, 198, 26, hWnd, NULL, NULL, NULL);
        hBtnPick = CreateWindowA("BUTTON", "", WS_CHILD | BS_OWNERDRAW, 236, 286, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_PICK, NULL, NULL);

        hStartInfoLbl = CreateWindowA("STATIC", "Start [Q]", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 286, 140, 26, hWnd, NULL, NULL, NULL);
        hBtnBindSnip = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 165, 252, 50, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_BIND_SNIP, NULL, NULL);
        hBtnPickStart = CreateWindowA("BUTTON", "", WS_CHILD | BS_OWNERDRAW, 221, 252, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_PICK_START, NULL, NULL);
        hBtnGearMode = CreateWindowW(L"BUTTON", L"Lamp", WS_CHILD | BS_OWNERDRAW | BS_NOTIFY, 223, 16, 56, 24, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_MODE, NULL, NULL);
        hBtnGearModeNeedle = CreateWindowW(L"BUTTON", L"Needle", WS_CHILD | BS_OWNERDRAW | BS_NOTIFY, 167, 16, 56, 24, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_MODE_NEEDLE, NULL, NULL);
        hLblGearMode = CreateWindowA("STATIC", "Gear mode", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 296, 145, 26, hWnd, NULL, NULL, NULL);
        SendMessageW(hLblGearMode,WM_SETFONT,(WPARAM)hFont,FALSE);
        hCmbNeedlePreset = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 20, 182, 154, 180, hWnd, (HMENU)(UINT_PTR)GR_ID_CMB_NEEDLE_PRESET, NULL, NULL);
        SendMessageW(hCmbNeedlePreset, CB_SETITEMHEIGHT, (WPARAM)-1, 26);
        SendMessageW(hCmbNeedlePreset, CB_SETDROPPEDWIDTH, 190, 0);   // the list opens wider than the field, to the right
        SetWindowLongPtrA(hCmbNeedlePreset, GWLP_WNDPROC, (LONG_PTR)ComboSubclassProc);
        hEdtNewNeedle = CreateWindowW(L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 23, 188, 148, 18, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_NEW_NEEDLE, NULL, NULL);
        SendMessageW(hEdtNewNeedle, WM_SETFONT, (WPARAM)hFont, FALSE);
        SetWindowLongPtrA(hEdtNewNeedle, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
        hLblDelNeedle = CreateWindowW(L"STATIC", L"Delete Profile?", WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_ENDELLIPSIS, 20, 182, 154, 26, hWnd, NULL, NULL, NULL);
        hBtnNewNeedle = CreateWindowW(L"BUTTON", L"+", WS_CHILD | BS_OWNERDRAW, 178, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_NEW_NEEDLE, NULL, NULL);
        hBtnDelNeedle = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW, 207, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_DEL_NEEDLE, NULL, NULL);
        hBtnRenNeedle = CreateWindowW(L"BUTTON", L"\x270E", WS_CHILD | BS_OWNERDRAW, 236, 182, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_REN_NEEDLE, NULL, NULL);
        hLblNeedleROI = CreateWindowA("STATIC", "Tachometer Area", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 252, 180, 26, hWnd, NULL, NULL, NULL);
        hBtnNeedleROI = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 236, 252, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_NEEDLE_ROI, NULL, NULL);
        hLblNeedleStart = CreateWindowA("STATIC", "Start Indicator", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 286, 180, 26, hWnd, NULL, NULL, NULL);
        hBtnNeedleStart = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW, 236, 286, 26, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_NEEDLE_START, NULL, NULL);
        hLblNeedleDuration = CreateWindowA("STATIC", "Press Duration (ms):", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 324, 140, 25, hWnd, NULL, NULL, NULL);
        hEdtNeedleDuration = CreateWindowA("EDIT", "15", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 187, 424, 69, 17, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_NEEDLE_DURATION, NULL, NULL);
        SetWindowLongPtrA(hEdtNeedleDuration, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
        for(int i=0;i<10;++i) {
            std::string label="RPM "+std::to_string(i+1)+"->"+std::to_string(i+2);
            hNeedleThresholdLbl[i]=CreateWindowA("STATIC",label.c_str(),WS_CHILD|SS_LEFT|SS_CENTERIMAGE,20,356+i*31,110,25,hWnd,NULL,NULL,NULL);
            hNeedleThresholdEdt[i]=CreateWindowA("EDIT","6500",WS_CHILD|ES_CENTER|ES_AUTOHSCROLL,89,99+i*35,69,17,hWnd,(HMENU)(UINT_PTR)(GR_ID_NEEDLE_THRESHOLD_BASE+i),NULL,NULL);
            SetWindowLongPtrA(hNeedleThresholdEdt[i],GWLP_WNDPROC,(LONG_PTR)EditSubclassProc);
            hNeedleThresholdUp[i]=CreateWindowW(L"BUTTON",L"",WS_CHILD|BS_OWNERDRAW,164,96+i*35,20,11,hWnd,(HMENU)(UINT_PTR)(GR_ID_NEEDLE_UP_BASE+i),NULL,NULL);
            hNeedleThresholdDn[i]=CreateWindowW(L"BUTTON",L"",WS_CHILD|BS_OWNERDRAW,164,108+i*35,20,11,hWnd,(HMENU)(UINT_PTR)(GR_ID_NEEDLE_DN_BASE+i),NULL,NULL);
        }


        hLblStuckTimeout = CreateWindowA("STATIC", "", WS_CHILD | SS_OWNERDRAW, 20, 300, 140, 25, hWnd, NULL, NULL, NULL);
        hEdtStuckTimeout = CreateWindowA("EDIT", "", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 187, 440, 69, 17, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_STUCK_TIMEOUT, NULL, NULL);
        SetWindowLongPtrA(hEdtStuckTimeout, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        hLblKeyHold = CreateWindowA("STATIC", "Click Duration (ms):", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 332, 140, 25, hWnd, NULL, NULL, NULL);
        hEdtKeyHold = CreateWindowA("EDIT", "", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 187, 472, 69, 17, hWnd, (HMENU)(UINT_PTR)GR_ID_EDT_KEY_HOLD, NULL, NULL);
        SetWindowLongPtrA(hEdtKeyHold, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        hLblWarmRecord = CreateWindowA("STATIC", "Record []", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 419, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnWarmRecord = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 185, 385, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_WARM_RECORD, NULL, NULL);
        hLblWarmPlay = CreateWindowA("STATIC", "Play []", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 451, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnWarmPlay = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 185, 417, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_WARM_PLAY, NULL, NULL);
        hLblClickEngine = CreateWindowA("STATIC", "Engine [F6]", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 509, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnClickEngine = CreateWindowA("BUTTON", "Bind", WS_CHILD | BS_OWNERDRAW, 185, 475, 60, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_CLICK_ENGINE, NULL, NULL);
        // The current hotkey values in these settings rows were too small at the
        // regular UI font size; use the same legible size for Warm and Click.
        SendMessageW(hLblWarmRecord, WM_SETFONT, (WPARAM)hHotkeyFont, FALSE);
        SendMessageW(hLblWarmPlay, WM_SETFONT, (WPARAM)hHotkeyFont, FALSE);
        SendMessageW(hLblClickEngine, WM_SETFONT, (WPARAM)hHotkeyFont, FALSE);
        hLblScreenshotMode = CreateWindowA("STATIC", "Screenshot Mode", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 534, 160, 26, hWnd, NULL, NULL, NULL);
        hBtnScreenshotMode = CreateWindowA("BUTTON", "", WS_CHILD | BS_OWNERDRAW, 208, 534, 48, 26, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_SCREENSHOT_MODE, NULL, NULL);
        hBtnKeyHoldDn = CreateWindowW(L"BUTTON", L"\x2212", WS_CHILD | BS_OWNERDRAW, 173, 467, 28, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_KEYHOLD_DN, NULL, NULL);
        hBtnKeyHoldUp = CreateWindowW(L"BUTTON", L"+", WS_CHILD | BS_OWNERDRAW, 259, 467, 28, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_KEYHOLD_UP, NULL, NULL);
        hBtnStuckDn = CreateWindowW(L"BUTTON", L"\x2212", WS_CHILD | BS_OWNERDRAW, 173, 507, 28, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_STUCK_DN, NULL, NULL);
        hBtnStuckUp = CreateWindowW(L"BUTTON", L"+", WS_CHILD | BS_OWNERDRAW, 259, 507, 28, 32, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_STUCK_UP, NULL, NULL);
        hBtnTabHotkeys = CreateWindowW(L"BUTTON", L"HOTKEYS", WS_CHILD | BS_OWNERDRAW, 20, 4, 93, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_TAB_HOTKEYS, NULL, NULL);
        hBtnTabGear = CreateWindowW(L"BUTTON", L"GEAR", WS_CHILD | BS_OWNERDRAW, 113, 4, 94, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_TAB_GEAR, NULL, NULL);
        hBtnTabGeneral = CreateWindowW(L"BUTTON", L"GENERAL", WS_CHILD | BS_OWNERDRAW, 207, 4, 93, 28, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_TAB_GENERAL, NULL, NULL);
        hBtnThemeDark = CreateWindowW(L"BUTTON", L"DARK", WS_CHILD | BS_OWNERDRAW, 171, 97, 56, 24, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_THEME_DARK, NULL, NULL);
        hBtnThemeLight = CreateWindowW(L"BUTTON", L"LIGHT", WS_CHILD | BS_OWNERDRAW, 227, 97, 56, 24, hWnd, (HMENU)(UINT_PTR)GR_ID_BTN_THEME_LIGHT, NULL, NULL);
        hLblStartArea = CreateWindowA("STATIC", "Start Area", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 33, 93, 140, 32, hWnd, NULL, NULL, NULL);
        hLblTheme = CreateWindowA("STATIC", "Theme", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 33, 93, 120, 32, hWnd, NULL, NULL, NULL);

        g_OldButtonProc = (WNDPROC)GetWindowLongPtrW(hBtnSettings, GWLP_WNDPROC);
        EnumChildWindows(hWnd, [](HWND child, LPARAM param) -> BOOL {
            char cls[32] = { 0 };
            GetClassNameA(child, cls, sizeof(cls));
            if (_stricmp(cls, "BUTTON") == 0) {
                SetWindowLongPtrW(child, GWLP_WNDPROC, (LONG_PTR)ButtonSubclassProc);
            }
            SendMessage(child, WM_SETFONT, (WPARAM)param, TRUE);
            return TRUE;
        }, (LPARAM)hFont);

        UpdateStatusText();
        UpdateNeedleUI();
        g_InitializingGearControls = false;
        SetTimer(hWnd, 1999, 250, nullptr);
        
        if (!g_GearKeyboardHook)
            g_GearKeyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, GearKeyboardHookProc, GetModuleHandleW(nullptr), 0);
        break;
    }
    case WM_LBUTTONDOWN: {
        POINT pt; GetCursorPos(&pt);
        POINT clientPt = pt;
        ScreenToClient(hWnd, &clientPt);

        if (!g_InSettings) {
            if (clientPt.x >= 175 && clientPt.x <= 255 && clientPt.y >= 195 && clientPt.y <= 227) {
                SetFocus(hEdtStartDelay);
                return 0;
            }
            int count = g_NeedleMode ? GetCurrentNeedleGearPreset().gearCount : (int)GetCurrentPreset().gears.size();
            for (int i = 0; i < count; ++i) {
                int y = 235 + i * 40;
                if (clientPt.x >= 175 && clientPt.x <= 255 && clientPt.y >= y && clientPt.y <= y + 32) {
                    SetFocus(hGearEdt[i]);
                    return 0;
                }
            }
        } else {
            const int yHold = 52 + UgUi::FirstRowDy + 4 * (UgUi::RowH + UgUi::Gap), yStuck = yHold + UgUi::RowH + UgUi::Gap;
            if (g_SettingsTab == 1 && clientPt.x >= 205 && clientPt.x <= 255 && clientPt.y >= yHold && clientPt.y <= yHold + 32) {
                SetFocus(hEdtKeyHold);
                return 0;
            }
            if (g_SettingsTab == 1 && !g_NeedleMode && clientPt.x >= 205 && clientPt.x <= 255 && clientPt.y >= yStuck && clientPt.y <= yStuck + 32) {
                SetFocus(hEdtStuckTimeout);
                return 0;
            }
        }

        HostBeginDrag();
        return 0;
    }
    case WM_MOUSEWHEEL: {
        SetForegroundWindow(hMainWnd);

        POINT pt;
        pt.x = GET_X_LPARAM(lParam);
        pt.y = GET_Y_LPARAM(lParam);
        HWND hHover = WindowFromPoint(pt);

        int gearIdx = -1;
        POINT clientPt = pt; ScreenToClient(hMainWnd, &clientPt);
        // One invisible wheel hitbox per gear: edit field through both arrow buttons.
        for (int i = 0; i < GR_MAX_GEARS; ++i) {
            if (!IsWindowVisible(hGearEdt[i])) continue;
            RECT editRc{}; GetWindowRect(hGearEdt[i], &editRc); MapWindowPoints(HWND_DESKTOP, hMainWnd, reinterpret_cast<POINT*>(&editRc), 2);
            RECT upRc{}; GetWindowRect(hGearBtnUp[i], &upRc); MapWindowPoints(HWND_DESKTOP, hMainWnd, reinterpret_cast<POINT*>(&upRc), 2);
            RECT dnRc{}; GetWindowRect(hGearBtnDn[i], &dnRc); MapWindowPoints(HWND_DESKTOP, hMainWnd, reinterpret_cast<POINT*>(&dnRc), 2);
            const int left = editRc.left - 6; const int right = std::max(editRc.right, std::max(upRc.right, dnRc.right));
            const int top = editRc.top - 7; const int bottom = editRc.bottom + 7;
            if (clientPt.x >= left && clientPt.x <= right && clientPt.y >= top && clientPt.y <= bottom) { gearIdx = i; break; }
        }

        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        if(g_NeedleMode) {
            NeedleGearPreset& np=GetCurrentNeedleGearPreset();
            if(hHover==hStartBtnUp || hHover==hStartBtnDn || hHover==hEdtStartDelay) {
                double dStep=(GetAsyncKeyState(VK_CONTROL)&0x8000)?100.0:10.0;
                np.startDelayMs=std::clamp(np.startDelayMs+(delta>0?dStep:-dStep),0.0,60000.0);
                g_LoadingData=true; SetTextIfChangedA(hEdtStartDelay,FormatDouble(np.startDelayMs)); g_LoadingData=false;
                NeedleEngine::SetStartDelay(np.startDelayMs); SaveNeedleGearConfig(); return 0;
            }
            if(gearIdx>=0 && gearIdx<np.gearCount && gearIdx<10 && delta!=0) {
                double step=1.0;
                np.thresholds[gearIdx]=std::clamp(np.thresholds[gearIdx]+(delta>0?step:-step),500.0,20000.0);
                g_LoadingData=true; SetTextIfChangedA(hGearEdt[gearIdx],FormatDouble(np.thresholds[gearIdx])); g_LoadingData=false;
                NeedleEngine::SetThresholds(np.thresholds); SaveNeedleGearConfig(); return 0;
            }
            return DefWindowProcW(hWnd,msg,wParam,lParam);
        }
        Preset& pr = GetCurrentPreset();
        double step = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 0.001 : 0.0001;

        if (hHover == hStartBtnUp || hHover == hStartBtnDn || hHover == hEdtStartDelay) {
            double dStep = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 100.0 : 10.0;
            if (delta > 0) pr.startDelayMs += dStep;
            else if (delta < 0) {
                pr.startDelayMs -= dStep;
                if (pr.startDelayMs < 0.0) pr.startDelayMs = 0.0;
            }
            SaveConfig();
            g_LoadingData = true;
            SetWindowTextA(hEdtStartDelay, FormatDouble(pr.startDelayMs).c_str());
            g_LoadingData = false;
            return 0;
        }

        if (gearIdx != -1 && gearIdx < (int)pr.gears.size()) {
            char liveText[128]{}; GetWindowTextA(hGearEdt[gearIdx], liveText, sizeof(liveText));
            char* liveEnd = nullptr; const double liveValue = std::strtod(liveText, &liveEnd);
            if (liveEnd != liveText && *liveEnd == '\0' && std::isfinite(liveValue) && liveValue > 0.0)
                pr.gears[gearIdx].delay = liveValue;
            if (delta > 0) {
                pr.gears[gearIdx].delay += step;
            } else if (delta < 0) {
                pr.gears[gearIdx].delay -= step;
                if (pr.gears[gearIdx].delay < 0.00001) pr.gears[gearIdx].delay = 0.00001;
            }
            SaveConfig();
            g_LoadingData = true;
            SetWindowTextA(hGearEdt[gearIdx], FormatDouble(pr.gears[gearIdx].delay).c_str());
            g_LoadingData = false;
            return 0;
        }
        break;
    }
    case WM_MEASUREITEM: {
        LPMEASUREITEMSTRUCT lpmis = (LPMEASUREITEMSTRUCT)lParam;
        if (lpmis->CtlID == GR_ID_CMB_PRESET || lpmis->CtlID == GR_ID_CMB_LAMP_PRESET || lpmis->CtlID == GR_ID_CMB_NEEDLE_PRESET) {
            lpmis->itemHeight = 22;
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT lpdis = (LPDRAWITEMSTRUCT)lParam;
        for (int gi = 0; gi < GR_MAX_GEARS; ++gi) {
            if (lpdis->hwndItem == hGearLbl[gi]) {
                const int w = lpdis->rcItem.right - lpdis->rcItem.left;
                const int h = lpdis->rcItem.bottom - lpdis->rcItem.top;
                HBRUSH bg = CreateSolidBrush(UG_CLR_CARD);
                FillRect(lpdis->hDC, &lpdis->rcItem, bg);
                DeleteObject(bg);

                SetBkMode(lpdis->hDC, TRANSPARENT);
                SetTextColor(lpdis->hDC, CLR_TEXT);
                HGDIOBJ oldFont = hFont ? SelectObject(lpdis->hDC, hFont) : nullptr;

                std::wstring leftStr  = L"Gear " + std::to_wstring(gi + 1);
                std::wstring rightStr = std::to_wstring(gi + 2);
                SIZE leftSz{};
                GetTextExtentPoint32W(lpdis->hDC, leftStr.c_str(), (int)leftStr.size(), &leftSz);

                RECT leftRc = lpdis->rcItem;
                DrawTextW(lpdis->hDC, leftStr.c_str(), -1, &leftRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                // Crisp, readable GDI+ vector arrow "→" centered vertically between Gear N and N+1
                const float arrowStartX = static_cast<float>(lpdis->rcItem.left + leftSz.cx + 7);
                const float arrowEndX   = arrowStartX + 11.0f;
                const float cy          = static_cast<float>(lpdis->rcItem.top) + static_cast<float>(h) * 0.5f + 0.5f;
                {
                    Gdiplus::Graphics g(lpdis->hDC);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                    Gdiplus::Color arrowCol = UgLerpColor(g_ugTheme.mutedC, g_ugTheme.textC, 0.55f);
                    Gdiplus::Pen pen(arrowCol, 1.50f);
                    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                    pen.SetLineJoin(Gdiplus::LineJoinRound);
                    g.DrawLine(&pen, arrowStartX, cy, arrowEndX, cy);
                    Gdiplus::GraphicsPath head;
                    head.AddLine(arrowEndX - 3.6f, cy - 3.3f, arrowEndX, cy);
                    head.AddLine(arrowEndX, cy, arrowEndX - 3.6f, cy + 3.3f);
                    g.DrawPath(&pen, &head);
                }

                RECT rightRc = lpdis->rcItem;
                rightRc.left = static_cast<LONG>(arrowEndX + 7.0f);
                DrawTextW(lpdis->hDC, rightStr.c_str(), -1, &rightRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                if (oldFont) SelectObject(lpdis->hDC, oldFont);
                return TRUE;
            }
        }
        if (lpdis->hwndItem == hLblStuckTimeout) {
            HBRUSH bg = CreateSolidBrush(UG_CLR_CARD);
            FillRect(lpdis->hDC, &lpdis->rcItem, bg);
            DeleteObject(bg);
            SetBkMode(lpdis->hDC, TRANSPARENT);
            SetTextColor(lpdis->hDC, (lpdis->itemState & ODS_DISABLED) ? g_ugTheme.dim : CLR_TEXT);
            HFONT font = reinterpret_cast<HFONT>(SendMessageW(hLblStuckTimeout, WM_GETFONT, 0, 0));
            HGDIOBJ oldFont = font ? SelectObject(lpdis->hDC, font) : nullptr;
            RECT textRc = lpdis->rcItem;
            textRc.left += 1;
            DrawTextA(lpdis->hDC, "Stuck Lamp Wait (ms)", -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            if (oldFont) SelectObject(lpdis->hDC, oldFont);
            return TRUE;
        }
        if (lpdis->CtlID == GR_ID_CMB_PRESET || lpdis->CtlID == GR_ID_CMB_LAMP_PRESET || lpdis->CtlID == GR_ID_CMB_NEEDLE_PRESET) {
            if (lpdis->itemID == (UINT)-1) return TRUE;
            if (lpdis->itemState & ODS_COMBOBOXEDIT) {
                InvalidateRect(lpdis->hwndItem, NULL, FALSE);
                return TRUE;
            }
            
            bool isSelected = (lpdis->itemState & ODS_SELECTED);
            bool isEdit = false;
            
            COLORREF bgColor = (isSelected && !isEdit) ? g_ugTheme.listSel : CLR_EDIT_BG;
            HBRUSH bgBrush = CreateSolidBrush(bgColor);
            FillRect(lpdis->hDC, &lpdis->rcItem, bgBrush);
            DeleteObject(bgBrush);
            
            SetBkMode(lpdis->hDC, TRANSPARENT);
            SetTextColor(lpdis->hDC, CLR_TEXT);
            
            wchar_t buf[256] = { 0 };
            SendMessageW(lpdis->hwndItem, CB_GETLBTEXT, lpdis->itemID, (LPARAM)buf);
            RECT textRc = lpdis->rcItem;
            textRc.left += 6;
            DrawTextW(lpdis->hDC, buf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        if (lpdis->CtlType == ODT_BUTTON) {
            if (lpdis->CtlID == GR_ID_BTN_SCREENSHOT_MODE) {
                const int w = lpdis->rcItem.right - lpdis->rcItem.left;
                const int h = lpdis->rcItem.bottom - lpdis->rcItem.top;
                HDC toggleDC = CreateCompatibleDC(lpdis->hDC);
                HBITMAP toggleBmp = toggleDC ? CreateCompatibleBitmap(lpdis->hDC, w, h) : nullptr;
                if (!toggleDC || !toggleBmp) {
                    if (toggleBmp) DeleteObject(toggleBmp);
                    if (toggleDC) DeleteDC(toggleDC);
                    return TRUE;
                }
                HGDIOBJ oldToggleBmp = SelectObject(toggleDC, toggleBmp);
                {
                Gdiplus::Graphics g(toggleDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::SolidBrush clearBg(Gdiplus::Color(255, GetRValue(UG_CLR_CARD), GetGValue(UG_CLR_CARD), GetBValue(UG_CLR_CARD)));
                g.FillRectangle(&clearBg, 0, 0, w, h);
                const bool on = g_screenshotMode.load(std::memory_order_relaxed);
                const float shotT = GearUiAnimationProgress(g_screenshotAnimStart, GR_SCREENSHOT_ANIMATION_MS);
                const float shotFrom = g_screenshotAnimFrom ? 1.0f : 0.0f;
                const float shotTo = on ? 1.0f : 0.0f;
                const float shotMix = g_screenshotAnimStart ? (shotFrom + (shotTo - shotFrom) * shotT) : shotTo;
                const bool pressed = (lpdis->itemState & ODS_SELECTED) != 0;
                const float trackW = 42.0f, trackH = 22.0f;
                const float tx = (w - trackW) * 0.5f;
                const float ty = (h - trackH) * 0.5f;
                Gdiplus::GraphicsPath track;
                track.AddArc(tx, ty, trackH, trackH, 90, 180);
                track.AddArc(tx + trackW - trackH, ty, trackH, trackH, 270, 180);
                track.CloseFigure();
                auto mixByte = [](int a, int b, float t) { return static_cast<BYTE>(std::clamp(a + (b - a) * t, 0.0f, 255.0f)); };
                const Gdiplus::Color offTrack = pressed ? g_ugTheme.btnTop[2] : g_ugTheme.fieldC;
                const Gdiplus::Color onTrack = pressed ? g_ugTheme.btnBorder[1] : g_ugTheme.toggleOnTrack;
                Gdiplus::Color trackColor(255, mixByte(offTrack.GetR(),onTrack.GetR(),shotMix), mixByte(offTrack.GetG(),onTrack.GetG(),shotMix), mixByte(offTrack.GetB(),onTrack.GetB(),shotMix));
                Gdiplus::SolidBrush trackBrush(trackColor);
                g.FillPath(&trackBrush, &track);
                const float knobD = 16.0f;
                const float knobLeft = tx + 3.0f;
                const float knobRight = tx + trackW - knobD - 3.0f;
                const float knobX = knobLeft + (knobRight - knobLeft) * shotMix;
                const float knobY = ty + (trackH - knobD) * 0.5f;
                Gdiplus::SolidBrush knobBrush(UgLerpColor(g_ugTheme.toggleOffKnob, g_ugTheme.toggleOnKnob, shotMix));
                g.FillEllipse(&knobBrush, knobX, knobY, knobD, knobD);
                }
                BitBlt(lpdis->hDC, lpdis->rcItem.left, lpdis->rcItem.top, w, h, toggleDC, 0, 0, SRCCOPY);
                SelectObject(toggleDC, oldToggleBmp);
                DeleteObject(toggleBmp);
                DeleteDC(toggleDC);
                return TRUE;
            }
            DrawGdiplusButton(lpdis);
            return TRUE;
        }
        break;
    }
    case UG_WM_THEME: {
        HBRUSH oldBg = hBgBrush, oldEdit = hEditBgBrush, oldCard = hCardBrush;
        hBgBrush = CreateSolidBrush(CLR_BG);
        hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
        hCardBrush = CreateSolidBrush(UG_CLR_CARD);
        SetClassLongPtrW(hWnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(hBgBrush));   // the class brush was hBgBrush
        if (oldBg) DeleteObject(oldBg);
        if (oldEdit) DeleteObject(oldEdit);
        if (oldCard) DeleteObject(oldCard);
        RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        return 0;
    }
    case WM_CTLCOLORBTN:
        // Safety net: if a button is ever erased it gets the card colour, not
        // the system button face colour.
        return (LRESULT)hCardBrush;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        HWND hCtl = (HWND)lParam;
        SetBkMode(hdc, TRANSPARENT);
        if (hCtl == hStatusLbl) {
            if(g_NeedleMode) {
                SetTextColor(hdc, (NeedleEngine::IsTracking() && NeedleEngine::IsStartActive()) ? g_ugTheme.ok : (NeedleEngine::IsTracking() ? g_ugTheme.warn : CLR_TEXT_MUTED));
            } else {
                int st = g_CurrentStatus.load();
                if (st == STATUS_RUNNING) SetTextColor(hdc, g_ugTheme.ok);
                else if (st == STATUS_WAITING_START) SetTextColor(hdc, g_ugTheme.warn);
                else SetTextColor(hdc, CLR_TEXT_MUTED);
            }
            return (LRESULT)hEditBgBrush;           // unified status pill matching WARM & CLICK
        }
        if (hCtl == hEdtStuckTimeout) {
            // A disabled EDIT asks for its colours through WM_CTLCOLORSTATIC.
            SetBkColor(hdc, CLR_EDIT_BG);
            SetTextColor(hdc, IsWindowEnabled(hCtl) ? CLR_TEXT : g_ugTheme.dim);
            return (LRESULT)hEditBgBrush;
        }
        SetTextColor(hdc, IsWindowEnabled(hCtl) ? CLR_TEXT : g_ugTheme.dim);
        return (LRESULT)hCardBrush;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wParam;
        SetBkColor(hdc, CLR_EDIT_BG);
        SetTextColor(hdc, CLR_TEXT);
        return (LRESULT)hEditBgBrush;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = (HDC)wParam;
        SetBkColor(hdc, CLR_EDIT_BG);
        SetTextColor(hdc, CLR_TEXT);
        return (LRESULT)hEditBgBrush;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdcScreen = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);

        // Compose the whole page in memory and copy only the invalid part to
        // the screen, so the background fill and the field boxes are never
        // visible as separate steps.
        HDC hdc = CreateCompatibleDC(hdcScreen);
        HBITMAP paintBmp = CreateCompatibleBitmap(hdcScreen, std::max<int>(1, rc.right), std::max<int>(1, rc.bottom));
        HGDIOBJ paintOldBmp = SelectObject(hdc, paintBmp);
        {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(CLR_BG), GetGValue(CLR_BG), GetBValue(CLR_BG)));
            g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);

        Gdiplus::SolidBrush editBoxBrush(Gdiplus::Color(255, GetRValue(CLR_EDIT_BG), GetGValue(CLR_EDIT_BG), GetBValue(CLR_EDIT_BG)));
        Gdiplus::Pen editBoxPen(Gdiplus::Color(255, GetRValue(CLR_BORDER), GetGValue(CLR_BORDER), GetBValue(CLR_BORDER)), 1.0f);

        auto DrawBox = [&](float bx, float by, float bw, float bh) {
            Gdiplus::GraphicsPath* bp = CreateRoundRectPath(bx + 1.0f, by + 1.0f, bw - 2.0f, bh - 2.0f, 5.0f);
            g.FillPath(&editBoxBrush, bp);
            g.DrawPath(&editBoxPen, bp);
            delete bp;
        };

        if (!g_InSettings) {
            // Unified status pill (matching WARM & CLICK) + unified 124x30 Needle/Lamp switch
            UgDrawField(g, 16, 2, 156, 28, 14.0f);
            UgDrawField(g, 180, 1, 124, 30, 9.0f);

            // Preset card.
            UgDrawCard(g, UgUi::CardX, UgUi::PresetCardTop, UgUi::CardW, UgUi::CardHeight(1));
            UgDrawCaption(g, UgUi::InnerX, UgUi::PresetCardTop + 17, L"PRESET");
            UgDrawField(g, UgUi::InnerX, UgUi::PresetRowY, UgUi::PresetComboW, UgUi::RowH);

            // Delays card: Start row + one row per gear + breathing gap + add/remove row.
            int count = g_NeedleMode ? GetCurrentNeedleGearPreset().gearCount : (int)GetCurrentPreset().gears.size();
            count = std::clamp(count, 1, GR_MAX_GEARS);
            UgDrawCard(g, UgUi::CardX, UgUi::NextCardTop, UgUi::CardW, UgUi::CardHeight(count + 2) + 6);
            UgDrawCaption(g, UgUi::InnerX, UgUi::NextCardTop + 17, g_NeedleMode ? L"RPM THRESHOLDS" : L"GEAR DELAYS");
            const int firstRowY = UgUi::NextCardTop + UgUi::FirstRowDy;
            UgDrawField(g, 175, firstRowY + 1, 80, UgUi::RowH - 2, 7.0f);
            for (int i = 0; i < count; ++i)
                UgDrawField(g, 175, firstRowY + (i + 1) * (UgUi::RowH + UgUi::Gap) + 1, 80, UgUi::RowH - 2, 7.0f);
        } else {
            const int tab = std::clamp(g_SettingsTab, 0, 2);
            const int cardTop = 52;
            const int hkPitch = 34;
            auto rowY = [&](int idx) { return cardTop + UgUi::FirstRowDy + idx * (UgUi::RowH + UgUi::Gap); };
            UgDrawField(g, UgUi::CardX, 0, UgUi::CardW, 36, 10.0f);                 // container of the tab strip
            if (tab == 0) {
                UgDrawCard(g, UgUi::CardX, cardTop, UgUi::CardW, UgUi::FirstRowDy - 2 + 8 * hkPitch + 12);
                UgDrawCaption(g, UgUi::InnerX, cardTop + 17, L"HOTKEYS");
            } else if (tab == 1) {
                UgDrawCard(g, UgUi::CardX, cardTop, UgUi::CardW, UgUi::CardHeight(6));
                UgDrawCaption(g, UgUi::InnerX, cardTop + 17, L"GEAR");
                UgDrawField(g, 163, rowY(0) + 1, 124, 30, 9.0f);                               // unified Needle / Lamp switch
                UgDrawField(g, UgUi::InnerX, rowY(1), UgUi::PresetComboW, UgUi::RowH);         // preset surface
                UgDrawField(g, 205, rowY(4) + 1, 50, UgUi::RowH - 2, 7.0f);                    // Click Duration value
                UgDrawField(g, 205, rowY(5) + 1, 50, UgUi::RowH - 2, 7.0f);                    // Stuck Lamp Wait value
            } else {
                UgDrawCard(g, UgUi::CardX, cardTop, UgUi::CardW, UgUi::CardHeight(1));
                UgDrawCaption(g, UgUi::InnerX, cardTop + 17, L"APPEARANCE");
                UgDrawField(g, 163, rowY(0) + 1, 124, 30, 9.0f);                               // unified Dark / Light switch
                const int sysTop = cardTop + UgUi::CardHeight(1) + UgUi::CardGap;
                UgDrawCard(g, UgUi::CardX, sysTop, UgUi::CardW, UgUi::CardHeight(1));
                UgDrawCaption(g, UgUi::InnerX, sysTop + 17, L"SYSTEM");
            }
        }
        } // GDI+ Graphics goes out of scope before the buffer is copied

        BitBlt(hdcScreen, ps.rcPaint.left, ps.rcPaint.top,
               ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
               hdc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(hdc, paintOldBmp);
        DeleteObject(paintBmp);
        DeleteDC(hdc);
        EndPaint(hWnd, &ps);
        break;
    }
    case HOST_WM_REFRESH_SETTINGS:
        UpdateUIValues();
        return 0;
    case GR_WM_UPDATE_STATUS:
        UpdateStatusText();
        break;
    case GR_WM_BINDING_SAVED:
        NeedleEngine::SetShiftKey(g_GearShiftHotkey);
        if (!SaveConfig())
            MessageBoxW(hWnd, L"Не удалось сохранить горячую клавишу Gear. Проверьте доступ к папке Config.", L"Macro Studio", MB_ICONERROR);
        UpdateUIValues();
        return 0;
    case GR_WM_UPDATE_UI:
        if (!g_Picking && !g_SnipArmed) {
            g_WindowHidden = false;
            if (g_hostWindow) ShowWindow(g_hostWindow, SW_RESTORE);
            else ShowWindow(hWnd, SW_RESTORE);
            SetForegroundWindow(g_hostWindow ? g_hostWindow : hWnd);
        }
        UpdateUIValues();
        break;
    case WM_HOTKEY:
        if (wParam == 1 && g_NeedleMode && !g_Binding && !g_BindingQuickEdit && !g_BindingGearShift && !g_BindingSnip) {
            ApplyNeedleThresholds();
            if (NeedleEngine::IsTracking()) {
                NeedleEngine::StopShifting();
            } else if (!NeedleEngine::HasROI()) {
                MessageBeep(MB_ICONWARNING);
            } else {
                // F5 may be pressed immediately after entering Needle mode. Start
                // tracking now; RPM calibration continues asynchronously in worker.
                if (!NeedleEngine::StartShifting()) MessageBeep(MB_ICONWARNING);
            }
            UpdateStatusText();
        } else if (wParam == 1 && !g_Binding && !g_BindingQuickEdit && !g_BindingGearShift && !g_BindingSnip) {
            g_MacroRunning = !g_MacroRunning;
            g_CurrentGearIndexAtomic.store(0, std::memory_order_relaxed);
            if (!g_MacroRunning) {
                g_CurrentStatus = STATUS_WAITING_LAUNCH;
            } else {
                g_CurrentStatus = (g_StartW > 0 && g_StartH > 0 && !g_StartTemplate.empty()) ? STATUS_WAITING_START : STATUS_RUNNING;
            }
            UpdateStatusText();
        } else if (wParam == 3 && !g_Binding && !g_BindingQuickEdit && !g_BindingGearShift && !g_BindingSnip) {
            HWND fg = GetForegroundWindow();
            if (fg != hWnd) {
                g_PrevForegroundWnd = fg;
                if (g_hostWindow && (!IsWindowVisible(g_hostWindow) || IsIconic(g_hostWindow))) {
                    ShowWindow(g_hostWindow, SW_RESTORE);
                    g_WindowHidden = false;
                } else if (!g_hostWindow && g_WindowHidden) {
                    g_WindowHidden = false;
                    ShowWindow(hWnd, SW_RESTORE);
                }
                SetForegroundWindow(g_hostWindow ? g_hostWindow : hWnd);
                SetFocus(hGearEdt[0]);
                int len = GetWindowTextLengthA(hGearEdt[0]);
                SendMessage(hGearEdt[0], EM_SETSEL, len, len);
            } else {
                SyncUItoData(true, true);
            }
        }
        break;
    case WM_COMMAND: {
        int wmId = LOWORD(wParam);
        int wmEvent = HIWORD(wParam);

        if ((wmId >= GR_ID_GEAR_EDT_BASE && wmId < GR_ID_GEAR_EDT_BASE + GR_MAX_GEARS) ||
            wmId == GR_ID_EDT_START_DELAY || wmId == GR_ID_EDT_STUCK_TIMEOUT || wmId == GR_ID_EDT_KEY_HOLD ||
            (wmId >= GR_ID_NEEDLE_THRESHOLD_BASE && wmId < GR_ID_NEEDLE_THRESHOLD_BASE+10)) {
            if (wmEvent == EN_CHANGE && !g_LoadingData && !g_InitializingGearControls) {
                char editBuf[128]{}; GetWindowTextA((HWND)lParam,editBuf,sizeof(editBuf));
                if (wmId == GR_ID_EDT_KEY_HOLD) {
                    // Click Duration is one shared Gear setting for both Lamp and Needle.
                    double minMs=0.0,maxMs=0.0;
                    if (TryParseKeyHoldDuration(editBuf,minMs,maxMs)) {
                        g_KeyHoldDurationStr=editBuf;
                        g_KeyHoldMinMs=minMs; g_KeyHoldMaxMs=maxMs;
                        for (auto& profile : g_NeedleAreaProfiles) profile.pressDurationMs=minMs;
                        if (g_NeedleMode) NeedleEngine::g_pressDurationMs=minMs;
                        SaveNeedleGearConfig();
                        SaveConfig();
                        SaveGearTimingSettings();
                    }
                } else {
                    char* endPtr=nullptr; double value=std::strtod(editBuf,&endPtr);
                    if(endPtr!=editBuf && *endPtr=='\0' && std::isfinite(value)) {
                        if(g_NeedleMode) {
                            NeedleGearPreset& np=GetCurrentNeedleGearPreset();
                            if(wmId==GR_ID_EDT_START_DELAY && value>=0.0 && value<=60000.0) { np.startDelayMs=value; NeedleEngine::SetStartDelay(value); SaveNeedleGearConfig(); }
                            else if(wmId>=GR_ID_GEAR_EDT_BASE && wmId<GR_ID_GEAR_EDT_BASE+10) {
                                int idx=wmId-GR_ID_GEAR_EDT_BASE;
                                if(idx<np.gearCount && idx<10 && value>=0.0 && value<=20000.0) { np.thresholds[idx]=value; NeedleEngine::SetThresholds(np.thresholds); SaveNeedleGearConfig(); }
                            }
                        } else if(wmId>=GR_ID_GEAR_EDT_BASE && wmId<GR_ID_GEAR_EDT_BASE+GR_MAX_GEARS) {
                            int idx=wmId-GR_ID_GEAR_EDT_BASE;
                            if(idx>=0 && idx<(int)GetCurrentPreset().gears.size() && value>=0.0) {
                                GetCurrentPreset().gears[idx].delay=value;
                                SaveConfig();
                            }
                        } else if(wmId==GR_ID_EDT_STUCK_TIMEOUT && value>=0.0 && value<=60000.0) {
                            g_StuckLampTimeoutMs=value;
                            SaveConfig();
                            SaveGearTimingSettings();
                        } else if(wmId==GR_ID_EDT_START_DELAY && value>=0.0 && value<=60000.0) {
                            GetCurrentPreset().startDelayMs=value;
                            SaveConfig();
                        }
                    }
                }
            }
            if (wmEvent == EN_KILLFOCUS && !g_LoadingData) {
                // Commit shared timing edits in either Gear mode.
                SyncUItoData(false, true);
            }
        }

        if ((wmId == GR_ID_CMB_PRESET || wmId == GR_ID_CMB_LAMP_PRESET || wmId == GR_ID_CMB_NEEDLE_PRESET)) {
            if (wmEvent == CBN_DROPDOWN) {
                HWND cmb = (HWND)lParam;
                if (wmId == GR_ID_CMB_PRESET) g_ComboPresetOpen = true;
                if (wmId == GR_ID_CMB_LAMP_PRESET) g_ComboLampOpen = true;
                if (wmId == GR_ID_CMB_NEEDLE_PRESET) g_ComboPresetOpen = true;
                
                COMBOBOXINFO cbi = { sizeof(COMBOBOXINFO) };
                if (GetComboBoxInfo(cmb, &cbi) && cbi.hwndList) {
                    ApplyCaptureAffinity(cbi.hwndList);
                    SetWindowTheme(cbi.hwndList, L"DarkMode_Explorer", NULL);

                    DWORD preference = 2;
                    DwmSetWindowAttribute(cbi.hwndList, 33, &preference, sizeof(preference));

                    WNDPROC currentProc = (WNDPROC)GetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC);
                    if (currentProc != ListSubclassProc) {
                        SetWindowLongPtrW(cbi.hwndList, GWLP_USERDATA, (LONG_PTR)currentProc);
                        SetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC, (LONG_PTR)ListSubclassProc);
                    }
                    const int selected = (int)SendMessageW(cmb, CB_GETCURSEL, 0, 0);
                    RECT listRc{}; GetClientRect(cbi.hwndList, &listRc);
                    const int itemHeight = (int)SendMessageW(cmb, CB_GETITEMHEIGHT, 0, 0);
                    const int visibleRows = itemHeight > 0 ? std::max(1, static_cast<int>((listRc.bottom - listRc.top) / itemHeight)) : 7;
                    if (selected != CB_ERR) SendMessageW(cbi.hwndList, LB_SETTOPINDEX, std::max(0, selected - visibleRows / 2), 0);
                }
                InvalidateRect(cmb, NULL, FALSE);
                UpdateWindow(cmb);
            }
            else if (wmEvent == CBN_CLOSEUP) {
                HWND cmb = (HWND)lParam;
                if (wmId == GR_ID_CMB_PRESET) g_ComboPresetOpen = false;
                if (wmId == GR_ID_CMB_LAMP_PRESET) g_ComboLampOpen = false;
                if (wmId == GR_ID_CMB_NEEDLE_PRESET) g_ComboLampOpen = false;
                InvalidateRect(cmb, NULL, FALSE);
                UpdateWindow(cmb);
            }
        }

        switch (wmId) {
        case GR_ID_BTN_SCREENSHOT_MODE: {
            const bool previous = g_screenshotMode.load(std::memory_order_relaxed);
            const bool enabled = !previous;
            g_screenshotAnimFrom = previous;
            g_screenshotAnimStart = GetTickCount64();
            StartGearUiAnimation(hWnd);
            g_screenshotMode.store(enabled, std::memory_order_relaxed);
            if (g_hostWindow && IsWindow(g_hostWindow))
                PostMessageW(g_hostWindow, HOST_WM_SET_CAPTURE_MODE, 0, 0);
            else
                ApplyCaptureAffinity(hWnd);
            if (g_hNeedlePreviewWnd && IsWindow(g_hNeedlePreviewWnd))
                ApplyCaptureAffinity(g_hNeedlePreviewWnd);
            InvalidateRect(hBtnScreenshotMode, nullptr, FALSE);
            return 0;
        }
        case GR_ID_BTN_TAB_HOTKEYS:
        case GR_ID_BTN_TAB_GEAR:
        case GR_ID_BTN_TAB_GENERAL: {
            const int newTab = wmId - GR_ID_BTN_TAB_HOTKEYS;
            if (newTab != g_SettingsTab) {
                g_tabAnimFrom = g_SettingsTab;
                g_SettingsTab = newTab;
                UpdateLayout();
                g_tabAnimStart = GetTickCount64();
                StartGearUiAnimation(hWnd);
            }
            return 0;
        }
        case GR_ID_BTN_THEME_DARK:
        case GR_ID_BTN_THEME_LIGHT: {
            const bool wantDark = (wmId == GR_ID_BTN_THEME_DARK);
            if (g_ugTheme.dark != wantDark) {
                g_themeAnimFrom = g_ugTheme.dark ? 0 : 1;
                g_themeAnimStart = GetTickCount64();
                StartGearUiAnimation(hWnd);
                UgSetTheme(wantDark);
            }
            return 0;
        }
        case GR_ID_BTN_MODE:
            SetGearMode(false);
            return 0;
        case GR_ID_BTN_MODE_NEEDLE:
            SetGearMode(true);
            return 0;
        case GR_ID_BTN_NEEDLE_ROI:
            g_NeedleSelectionMode=1;
            if(g_hostWindow) ShowWindow(g_hostWindow,SW_HIDE); else ShowWindow(hWnd,SW_HIDE);
            PostMessageW(hWnd,GR_WM_START_SNIP,0,0);
            return 0;
        case GR_ID_BTN_NEEDLE_START:
            g_NeedleSelectionMode=2;
            if(g_hostWindow) ShowWindow(g_hostWindow,SW_HIDE); else ShowWindow(hWnd,SW_HIDE);
            PostMessageW(hWnd,GR_WM_START_SNIP,0,0);
            return 0;
        case GR_ID_BTN_MINIMIZE:
        case GR_ID_BTN_CLOSE:
            break;
        case GR_ID_BTN_SETTINGS:
            SendMessageW(hWnd, WM_SETREDRAW, FALSE, 0);
            g_InSettings = true;
            g_CreatingPreset = false;
            g_RenamingPreset = false;
            g_DeletingPreset = false;
            g_CreatingLamp = false;
            g_RenamingLamp = false;
            g_DeletingLamp = false;
            g_NeedleCreating = false;
            g_NeedleRenaming = false;
            g_NeedleDeleting = false;
            UpdateUIValues();
            SendMessageW(hWnd, WM_SETREDRAW, TRUE, 0);
            RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
            break;
        case GR_ID_BTN_BACK:
            SendMessageW(hWnd, WM_SETREDRAW, FALSE, 0);
            g_InSettings = false;
            g_CreatingLamp = false;
            g_RenamingLamp = false;
            g_DeletingLamp = false;
            g_NeedleCreating = false;
            g_NeedleRenaming = false;
            g_NeedleDeleting = false;
            SyncUItoData(false, true);
            UpdateUIValues();
            SendMessageW(hWnd, WM_SETREDRAW, TRUE, 0);
            RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
            break;
        case GR_ID_BTN_WARM_RECORD:
            if (WarmUpModule::app::g_main) PostMessageW(WarmUpModule::app::g_main, WM_COMMAND, MAKEWPARAM(WarmUpModule::app::BTN_RECORD, BN_CLICKED), 0);
            SetWindowTextA(hBtnWarmRecord, "Press...");
            InvalidateRect(hBtnWarmRecord, NULL, FALSE);
            return 0;
        case GR_ID_BTN_WARM_PLAY:
            if (WarmUpModule::app::g_main) PostMessageW(WarmUpModule::app::g_main, WM_COMMAND, MAKEWPARAM(WarmUpModule::app::BTN_HK_PLAY, BN_CLICKED), 0);
            SetWindowTextA(hBtnWarmPlay, "Press...");
            InvalidateRect(hBtnWarmPlay, NULL, FALSE);
            return 0;
        case GR_ID_BTN_CLICK_ENGINE:
            if (ClickerModule::g_hwndMain) PostMessageW(ClickerModule::g_hwndMain, WM_COMMAND, MAKEWPARAM(ClickerModule::CK_ID_BTN_ENGINE, BN_CLICKED), 0);
            SetWindowTextA(hBtnClickEngine, "Press...");
            InvalidateRect(hBtnClickEngine, NULL, FALSE);
            return 0;
        case GR_ID_BTN_BIND_HIDE:
            if (ClickerModule::g_hwndMain && IsWindow(ClickerModule::g_hwndMain)) {
                PostMessageW(ClickerModule::g_hwndMain, WM_COMMAND, MAKEWPARAM(ClickerModule::CK_ID_BTN_SHOWHIDE, BN_CLICKED), 0);
                SetTextIfChangedA(hBtnBindHide, "Press...");
                InvalidateRect(hBtnBindHide, NULL, FALSE);
            }
            break;
        case GR_ID_BTN_BIND_QUICK_EDIT:
            g_BindingQuickEdit = true;
            g_WaitRelease = true;
            SetWindowTextA(hBtnBindQuickEdit, "Press...");
            InvalidateRect(hBtnBindQuickEdit, NULL, FALSE);
            break;
        case GR_ID_BTN_BIND_GEAR_SHIFT:
            g_BindingGearShift = true;
            g_WaitRelease = true;
            SetWindowTextA(hBtnBindGearShift, "Press...");
            InvalidateRect(hBtnBindGearShift, NULL, FALSE);
            break;
        case GR_ID_BTN_BIND_SNIP:
            g_BindingSnip = true;
            g_WaitRelease = true;
            SetWindowTextA(hBtnBindSnip, "Press...");
            InvalidateRect(hBtnBindSnip, NULL, FALSE);
            break;
        case GR_ID_BTN_BIND:
            g_Binding = true;
            g_WaitRelease = true;
            SetWindowTextA(hBtnBind, "Press...");
            InvalidateRect(hBtnBind, NULL, FALSE);
            break;
        case GR_ID_BTN_PICK:
            if(g_NeedleMode) {
                g_NeedleSelectionMode=1;
                if(g_hostWindow) ShowWindow(g_hostWindow,SW_HIDE); else ShowWindow(hWnd,SW_HIDE);
                PostMessageW(hWnd,GR_WM_START_SNIP,0,0);
            } else {
                g_Picking=true; g_WaitRelease=true;
                if(g_hostWindow) ShowWindow(g_hostWindow,SW_HIDE); else ShowWindow(hWnd,SW_HIDE);
            }
            break;
        case GR_ID_BTN_PICK_START:
            if(g_NeedleMode) g_NeedleSelectionMode=2;
            g_SnipArmed=true;
            if(g_hostWindow) ShowWindow(g_hostWindow,SW_HIDE); else ShowWindow(hWnd,SW_HIDE);
            break;
        case GR_ID_BTN_KEYHOLD_DN:
        case GR_ID_BTN_KEYHOLD_UP: {
            // Click Duration stepper: shifts a single value, or both ends of a "min-max" range, by 1 ms.
            char buf[128]{}; GetWindowTextA(hEdtKeyHold, buf, static_cast<int>(sizeof(buf)));
            double mn = g_KeyHoldMinMs, mx = g_KeyHoldMaxMs;
            if (!TryParseKeyHoldDuration(buf, mn, mx)) { mn = g_KeyHoldMinMs; mx = g_KeyHoldMaxMs; }
            const double d = (wmId == GR_ID_BTN_KEYHOLD_UP) ? 1.0 : -1.0;
            mn = std::clamp(mn + d, 1.0, 5000.0);
            mx = std::clamp(mx + d, 1.0, 5000.0);
            if (mx < mn) mx = mn;
            const std::string text = (mn == mx) ? FormatDouble(mn) : (FormatDouble(mn) + "-" + FormatDouble(mx));
            SetWindowTextA(hEdtKeyHold, text.c_str());   // EN_CHANGE validates, stores and saves it
            break;
        }
        case GR_ID_BTN_STUCK_DN:
        case GR_ID_BTN_STUCK_UP: {
            // Stuck Lamp Wait stepper: 50 ms per click, 0..60000 ms.
            char buf[128]{}; GetWindowTextA(hEdtStuckTimeout, buf, static_cast<int>(sizeof(buf)));
            char* end = nullptr;
            double v = std::strtod(buf, &end);
            if (end == buf || !std::isfinite(v)) v = g_StuckLampTimeoutMs;
            v = std::clamp(v + ((wmId == GR_ID_BTN_STUCK_UP) ? 50.0 : -50.0), 0.0, 60000.0);
            SetWindowTextA(hEdtStuckTimeout, FormatDouble(v).c_str());
            break;
        }
        case GR_ID_BTN_COPY_PRESET: {
            SyncUItoData(false, true);
            std::string out;
            if (g_NeedleMode) {
                const NeedleGearPreset& np = GetCurrentNeedleGearPreset();
                out = FormatDouble(np.startDelayMs);
                const int cnt = std::clamp(np.gearCount, 1, 10);
                for (int i = 0; i < cnt; ++i) {
                    out += "\r\n";
                    out += FormatDouble(np.thresholds[i]);
                }
            } else {
                const Preset& pr = GetCurrentPreset();
                out = FormatDouble(pr.startDelayMs);
                for (const auto& g : pr.gears) {
                    out += "\r\n";
                    out += FormatDouble(g.delay);
                }
            }
            const std::wstring wout = S2W(out);
            if (OpenClipboard(hWnd)) {
                EmptyClipboard();
                const size_t bytes = (wout.size() + 1) * sizeof(wchar_t);
                HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
                if (hMem) {
                    void* ptr = GlobalLock(hMem);
                    if (ptr) {
                        std::memcpy(ptr, wout.c_str(), bytes);
                        GlobalUnlock(hMem);
                        if (!SetClipboardData(CF_UNICODETEXT, hMem)) GlobalFree(hMem);
                    } else GlobalFree(hMem);
                }
                CloseClipboard();
                g_copyFeedbackUntilMs = GetTickCount64() + 750;
                SetTimer(hWnd, GR_TIMER_CLIP_FEEDBACK, 760, nullptr);
                if (hBtnCopyPreset) InvalidateRect(hBtnCopyPreset, nullptr, FALSE);
            }
            break;
        }
        case GR_ID_BTN_PASTE_PRESET: {
            std::wstring clipText;
            if (OpenClipboard(hWnd)) {
                HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                if (hData) {
                    const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(hData));
                    if (p) { clipText = p; GlobalUnlock(hData); }
                }
                CloseClipboard();
            }
            if (clipText.empty()) break;

            std::vector<double> vals;
            std::string utf8 = W2S(clipText);
            std::istringstream iss(utf8);
            std::string line;
            while (std::getline(iss, line)) {
                for (char& ch : line) if (ch == ',') ch = '.';
                const size_t a = line.find_first_not_of(" \t\r\n");
                if (a == std::string::npos) continue;
                const size_t b = line.find_last_not_of(" \t\r\n");
                std::string tok = line.substr(a, b - a + 1);
                char* endPtr = nullptr;
                const double v = std::strtod(tok.c_str(), &endPtr);
                if (endPtr != tok.c_str() && std::isfinite(v) && v >= 0.0) {
                    vals.push_back(v);
                    if (vals.size() >= GR_MAX_GEARS + 1) break;
                }
            }
            if (vals.size() < 2) {
                MessageBeep(MB_ICONWARNING);
                break;
            }

            if (g_NeedleMode) {
                NeedleGearPreset& np = GetCurrentNeedleGearPreset();
                np.startDelayMs = std::clamp(vals[0], 0.0, 60000.0);
                const int newCnt = std::clamp(static_cast<int>(vals.size()) - 1, 1, 10);
                np.gearCount = newCnt;
                for (int i = 0; i < newCnt; ++i) {
                    np.thresholds[i] = std::clamp(vals[static_cast<size_t>(i + 1)], 500.0, 20000.0);
                }
                NeedleEngine::SetStartDelay(np.startDelayMs);
                NeedleEngine::SetGearCount(np.gearCount);
                NeedleEngine::SetThresholds(np.thresholds);
                SaveNeedleGearConfig();
                UpdateNeedleUI();
            } else {
                Preset& pr = GetCurrentPreset();
                pr.startDelayMs = std::clamp(vals[0], 0.0, 60000.0);
                const int newCnt = std::clamp(static_cast<int>(vals.size()) - 1, 1, GR_MAX_GEARS);
                pr.gears.resize(static_cast<size_t>(newCnt));
                for (int i = 0; i < newCnt; ++i) {
                    pr.gears[static_cast<size_t>(i)].delay = std::max(0.0, vals[static_cast<size_t>(i + 1)]);
                }
                SaveConfig();
                UpdateUIValues();
            }
            g_pasteFeedbackUntilMs = GetTickCount64() + 750;
            SetTimer(hWnd, GR_TIMER_CLIP_FEEDBACK, 760, nullptr);
            InvalidateGearContentArea(hWnd);
            break;
        }
        case GR_ID_BTN_ADD_GEAR: {
            if(g_NeedleMode) {
                ApplyNeedleThresholds(); NeedleGearPreset& np=GetCurrentNeedleGearPreset();
                if(np.gearCount<10) { int i=np.gearCount++; np.thresholds[i]=(i>0?np.thresholds[i-1]+500.0:6500.0); SaveNeedleGearConfig(); UpdateNeedleUI(); }
                break;
            }
            SyncUItoData(false, true);
            Preset& pr = GetCurrentPreset();
            if (pr.gears.size() < GR_MAX_GEARS) {
                const int changedIndex = static_cast<int>(pr.gears.size());
                const int oldWinH = 235 + changedIndex * 40 + 65;
                pr.gears.push_back({ GetDefaultGearDelay(changedIndex) });
                SaveConfig();
                UpdateUIValues();
                const int newWinH = 235 + static_cast<int>(pr.gears.size()) * 40 + 65;
                RECT dirty{ 0, 235 + changedIndex * 40 - 8, HOST_W, std::max(oldWinH, newWinH) };
                RedrawWindow(hWnd, &dirty, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
            }
            break;
        }
        case GR_ID_BTN_SUB_GEAR: {
            if(g_NeedleMode) {
                ApplyNeedleThresholds(); NeedleGearPreset& np=GetCurrentNeedleGearPreset();
                if(np.gearCount>1) { --np.gearCount; SaveNeedleGearConfig(); UpdateNeedleUI(); }
                break;
            }
            SyncUItoData(false, true);
            Preset& pr = GetCurrentPreset();
            if (pr.gears.size() > 1) {
                const int changedIndex = static_cast<int>(pr.gears.size()) - 1;
                const int oldWinH = 235 + static_cast<int>(pr.gears.size()) * 40 + 65;
                pr.gears.pop_back();
                SaveConfig();
                UpdateUIValues();
                const int newWinH = 235 + static_cast<int>(pr.gears.size()) * 40 + 65;
                RECT dirty{ 0, 235 + changedIndex * 40 - 8, HOST_W, std::max(oldWinH, newWinH) };
                RedrawWindow(hWnd, &dirty, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
            }
            break;
        }
        case GR_ID_CMB_PRESET:
            if (wmEvent == CBN_SELCHANGE) {
                int sel=(int)SendMessageW(hCmbPreset,CB_GETCURSEL,0,0);
                if(sel!=CB_ERR) {
                    wchar_t name[128]{}; SendMessageW(hCmbPreset,CB_GETLBTEXT,sel,(LPARAM)name);
                    if(name[0]) {
                        if(g_NeedleMode) {
                            ApplyNeedleThresholds();
                            g_CurrentNeedleGearPresetName=name;
                            NeedleGearPreset& gp=GetCurrentNeedleGearPreset();
                            NeedleEngine::SetThresholds(gp.thresholds);
                            NeedleEngine::SetStartDelay(gp.startDelayMs);
                            NeedleEngine::SetGearCount(gp.gearCount);
                            NeedleEngine::g_pressDurationMs=g_KeyHoldMinMs;
                            NeedleEngine::SetShiftKey(g_GearShiftHotkey);
                            SaveNeedleGearConfig();
                        } else {
                            g_CurrentPresetName=name; SaveConfig();
                        }
                        UpdateUIValues(); InvalidateGearContentArea(hMainWnd);
                    }
                }
            }
            break;
        case GR_ID_BTN_NEW_PRESET: {
            if(g_NeedleMode) {
                if(g_NeedleCreating||g_NeedleRenaming||g_NeedleDeleting) { g_NeedleCreating=g_NeedleRenaming=g_NeedleDeleting=false; UpdateLayout(); UpdateNeedleUI(); break; }
                ApplyNeedleThresholds(); g_NeedleCreating=true; g_NeedleRenaming=false; g_NeedleDeleting=false;
                UpdateLayout(); SetWindowTextW(hEdtNewPreset,L""); SetFocus(hEdtNewPreset); break;
            }
            bool isActionActive = (g_CreatingPreset || g_RenamingPreset || g_DeletingPreset);
            if (isActionActive) {
                g_CreatingPreset = false;
                g_RenamingPreset = false;
                g_DeletingPreset = false;
                UpdateUIValues();
                InvalidateGearPresetArea(hWnd);
                break;
            }
            SyncUItoData(false, true);
            g_CreatingPreset = true;
            UpdateLayout();
            SetWindowTextW(hEdtNewPreset, L"");
            SetFocus(hEdtNewPreset);
            InvalidateGearPresetArea(hWnd);
            break;
        }
        case GR_ID_BTN_DEL_PRESET: {
            if(g_NeedleMode) {
                if(!g_NeedleCreating&&!g_NeedleRenaming&&g_NeedleGearProfiles.size()>1) { g_NeedleDeleting=true; SetWindowTextW(hLblDelPreset,(L"Delete \""+g_CurrentNeedleGearPresetName+L"\"?").c_str()); UpdateLayout(); }
                break;
            }
            if (g_CreatingPreset || g_RenamingPreset) break;
            if (g_Presets.size() > 1) {
                g_DeletingPreset = true;
                SetWindowTextW(hLblDelPreset, (L"Delete \"" + g_CurrentPresetName + L"\"?").c_str());
                UpdateLayout();
                InvalidateGearPresetArea(hWnd);
            }
            break;
        }
        case GR_ID_BTN_REN_PRESET: {
            if(g_NeedleMode) {
                if(g_NeedleDeleting) {
                    g_NeedleGearProfiles.erase(std::remove_if(g_NeedleGearProfiles.begin(),g_NeedleGearProfiles.end(),[](const NeedleGearPreset& p){return p.name==g_CurrentNeedleGearPresetName;}),g_NeedleGearProfiles.end());
                    if(g_NeedleGearProfiles.empty()) g_NeedleGearProfiles.push_back({});
                    g_CurrentNeedleGearPresetName=g_NeedleGearProfiles.front().name; g_NeedleDeleting=false; SaveNeedleGearConfig(); UpdateNeedleUI(); UpdateLayout(); break;
                }
                if(g_NeedleCreating||g_NeedleRenaming) {
                    wchar_t b[128]{}; GetWindowTextW(hEdtNewPreset,b,128); std::wstring name=NormalizeClassSortString(b);
                    bool exists=std::any_of(g_NeedleGearProfiles.begin(),g_NeedleGearProfiles.end(),[&](const NeedleGearPreset& p){return _wcsicmp(p.name.c_str(),name.c_str())==0;});
                    if(!name.empty() && (!exists || (g_NeedleRenaming && _wcsicmp(name.c_str(),g_CurrentNeedleGearPresetName.c_str())==0))) {
                        if(g_NeedleCreating) { NeedleGearPreset np=GetCurrentNeedleGearPreset(); np.name=name; g_NeedleGearProfiles.push_back(np); }
                        else GetCurrentNeedleGearPreset().name=name;
                        g_CurrentNeedleGearPresetName=name; SaveNeedleGearConfig();
                    }
                    g_NeedleCreating=g_NeedleRenaming=false; UpdateNeedleUI(); UpdateLayout(); break;
                }
                ApplyNeedleThresholds(); g_NeedleRenaming=true; SetWindowTextW(hEdtNewPreset,g_CurrentNeedleGearPresetName.c_str()); UpdateLayout(); SetFocus(hEdtNewPreset); break;
            }
            if (g_DeletingPreset) {
                g_DeletingPreset = false;
                if (g_Presets.size() > 1) {
                    g_Presets.erase(std::remove_if(g_Presets.begin(), g_Presets.end(),
                        [](const Preset& p) { return p.name == g_CurrentPresetName; }), g_Presets.end());
                    g_CurrentPresetName = g_Presets[0].name;
                    SaveConfig();
                }
                UpdateUIValues();
                InvalidateGearPresetArea(hWnd);
                break;
            }
            if (g_CreatingPreset) {
                wchar_t buf[128];
                GetWindowTextW(hEdtNewPreset, buf, 128);
                std::wstring name = NormalizeClassSortString(buf);
                if (!name.empty()) {
                    bool exists = false;
                    for (auto& p : g_Presets) if (_wcsicmp(p.name.c_str(), name.c_str()) == 0) exists = true;
                    if (!exists) {
                        g_Presets.push_back({ name, 0.0, {{GetDefaultGearDelay(0)}, {GetDefaultGearDelay(1)}, {GetDefaultGearDelay(2)}} });
                        g_CurrentPresetName = name;
                        SaveConfig();
                    }
                }
                g_CreatingPreset = false;
                UpdateUIValues();
                InvalidateGearPresetArea(hWnd);
                break;
            }
            if (g_RenamingPreset) {
                wchar_t buf[128];
                GetWindowTextW(hEdtNewPreset, buf, 128);
                std::wstring name = NormalizeClassSortString(buf);
                if (!name.empty() && name != g_CurrentPresetName) {
                    bool exists = false;
                    for (auto& p : g_Presets) if (_wcsicmp(p.name.c_str(), name.c_str()) == 0) exists = true;
                    if (!exists) {
                        for (auto& p : g_Presets) {
                            if (p.name == g_CurrentPresetName) { p.name = name; break; }
                        }
                        g_CurrentPresetName = name;
                        SaveConfig();
                    }
                }
                g_RenamingPreset = false;
                UpdateUIValues();
                InvalidateGearPresetArea(hWnd);
                break;
            }
            SyncUItoData(false, true);
            g_RenamingPreset = true;
            UpdateLayout();
            SetWindowTextW(hEdtNewPreset, g_CurrentPresetName.c_str());
            SetFocus(hEdtNewPreset);
            InvalidateGearPresetArea(hWnd);
            break;
        }
        case GR_ID_CMB_LAMP_PRESET:
            if (wmEvent == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(hCmbLampPreset, CB_GETCURSEL, 0, 0);
                if (sel != CB_ERR) {
                    wchar_t buf[128] = { 0 };
                    SendMessageW(hCmbLampPreset, CB_GETLBTEXT, sel, (LPARAM)buf);
                    if (buf[0] != L'\0') {
                        if (g_NeedleMode) {
                            g_CurrentNeedleAreaPresetName = buf;
                            NeedleAreaPreset& ap = GetCurrentNeedleAreaPreset();
                            g_KeyHoldMinMs = ap.pressDurationMs;
                            g_KeyHoldMaxMs = ap.pressDurationMs;
                            g_KeyHoldDurationStr = FormatDouble(ap.pressDurationMs);
                            NeedleEngine::g_pressDurationMs = g_KeyHoldMinMs;
                            NeedleEngine::SetShiftKey(g_GearShiftHotkey);
                            NeedleEngine::SetStartIndicator(ap.startX, ap.startY, ap.startW, ap.startH, ap.startTemplate);
                            if (ap.hasROI) {
                                if (!ap.calibrationValid) NeedleEngine::InvalidateCalibration();
                                NeedleEngine::ConfigureROI(ap.roiX, ap.roiY);
                                if (ap.calibrationValid)
                                    NeedleEngine::RestoreCalibration(ap.calibrationCx, ap.calibrationCy, ap.calibrationRadius,
                                        ap.calibrationZeroAngle, ap.calibrationSweepSpan, ap.calibrationSweepDir, ap.calibrationTickAngles);
                                NeedleEngine::StartWorker();
                            } else NeedleEngine::ResetROI();
                            SaveNeedleGearConfig();
                            SaveConfig();
                        } else {
                            g_CurrentLampPresetName = buf;
                            LampProfile& clp = GetCurrentLampPreset();
                            g_TargetX = clp.targetX;
                            g_TargetY = clp.targetY;
                            g_TargetColor = clp.targetColor;
                            g_StartX = clp.startX;
                            g_StartY = clp.startY;
                            g_StartW = clp.startW;
                            g_StartH = clp.startH;
                            g_StartTemplate = clp.startTemplate;
                            SaveConfig();
                        }
                        UpdateUIValues();
                    }
                }
            }
            break;
        case GR_ID_BTN_NEW_LAMP: {
            bool isLampActionActive = (g_CreatingLamp || g_RenamingLamp || g_DeletingLamp);
            if (isLampActionActive) {
                g_CreatingLamp = false;
                g_RenamingLamp = false;
                g_DeletingLamp = false;
                UpdateUIValues();
                InvalidateGearLampArea(hWnd);
                break;
            }
            g_CreatingLamp = true;
            UpdateLayout();
            SetWindowTextW(hEdtNewLamp, L"");
            SetFocus(hEdtNewLamp);
            InvalidateGearLampArea(hWnd);
            break;
        }
        case GR_ID_BTN_DEL_LAMP: {
            if (g_CreatingLamp || g_RenamingLamp) break;
            if (g_NeedleMode) {
                if (g_NeedleAreaProfiles.size() > 1) {
                    g_DeletingLamp = true;
                    SetWindowTextW(hLblDelLamp, (L"Delete \"" + g_CurrentNeedleAreaPresetName + L"\"?").c_str());
                    UpdateLayout();
                    InvalidateGearLampArea(hWnd);
                }
                break;
            }
            if (g_LampPresets.size() > 1) {
                g_DeletingLamp = true;
                SetWindowTextW(hLblDelLamp, (L"Delete \"" + g_CurrentLampPresetName + L"\"?").c_str());
                UpdateLayout();
                InvalidateGearLampArea(hWnd);
            }
            break;
        }
        case GR_ID_BTN_REN_LAMP: {
            if (g_NeedleMode) {
                if (g_DeletingLamp) {
                    g_DeletingLamp = false;
                    if (g_NeedleAreaProfiles.size() > 1) {
                        g_NeedleAreaProfiles.erase(std::remove_if(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
                            [](const NeedleAreaPreset& p) { return p.name == g_CurrentNeedleAreaPresetName; }), g_NeedleAreaProfiles.end());
                        g_CurrentNeedleAreaPresetName = g_NeedleAreaProfiles.front().name;
                        NeedleAreaPreset& ap = GetCurrentNeedleAreaPreset();
                        g_KeyHoldMinMs = ap.pressDurationMs;
                        g_KeyHoldMaxMs = ap.pressDurationMs;
                        g_KeyHoldDurationStr = FormatDouble(ap.pressDurationMs);
                        NeedleEngine::g_pressDurationMs = g_KeyHoldMinMs;
                        NeedleEngine::SetStartIndicator(ap.startX, ap.startY, ap.startW, ap.startH, ap.startTemplate);
                        if (ap.hasROI) {
                            if (!ap.calibrationValid) NeedleEngine::InvalidateCalibration();
                            NeedleEngine::ConfigureROI(ap.roiX, ap.roiY);
                            if (ap.calibrationValid)
                                NeedleEngine::RestoreCalibration(ap.calibrationCx, ap.calibrationCy, ap.calibrationRadius,
                                    ap.calibrationZeroAngle, ap.calibrationSweepSpan, ap.calibrationSweepDir, ap.calibrationTickAngles);
                            NeedleEngine::StartWorker();
                        } else NeedleEngine::ResetROI();
                        SaveNeedleGearConfig();
                        SaveConfig();
                    }
                    UpdateUIValues();
                    InvalidateGearLampArea(hWnd);
                    break;
                }
                if (g_CreatingLamp) {
                    wchar_t buf[128];
                    GetWindowTextW(hEdtNewLamp, buf, 128);
                    std::wstring name = NormalizeClassSortString(buf);
                    if (!name.empty()) {
                        bool exists = std::any_of(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
                            [&](const NeedleAreaPreset& p) { return _wcsicmp(p.name.c_str(), name.c_str()) == 0; });
                        if (!exists) {
                            NeedleAreaPreset ap = GetCurrentNeedleAreaPreset();
                            ap.name = name;
                            g_NeedleAreaProfiles.push_back(std::move(ap));
                            g_CurrentNeedleAreaPresetName = name;
                            SaveNeedleGearConfig();
                            SaveConfig();
                        }
                    }
                    g_CreatingLamp = false;
                    UpdateUIValues();
                    InvalidateGearLampArea(hWnd);
                    break;
                }
                if (g_RenamingLamp) {
                    wchar_t buf[128];
                    GetWindowTextW(hEdtNewLamp, buf, 128);
                    std::wstring name = NormalizeClassSortString(buf);
                    if (!name.empty() && name != g_CurrentNeedleAreaPresetName) {
                        bool exists = std::any_of(g_NeedleAreaProfiles.begin(), g_NeedleAreaProfiles.end(),
                            [&](const NeedleAreaPreset& p) { return _wcsicmp(p.name.c_str(), name.c_str()) == 0; });
                        if (!exists) {
                            for (auto& ap : g_NeedleAreaProfiles) {
                                if (ap.name == g_CurrentNeedleAreaPresetName) { ap.name = name; break; }
                            }
                            g_CurrentNeedleAreaPresetName = name;
                            SaveNeedleGearConfig();
                            SaveConfig();
                        }
                    }
                    g_RenamingLamp = false;
                    UpdateUIValues();
                    InvalidateGearLampArea(hWnd);
                    break;
                }
                g_RenamingLamp = true;
                UpdateLayout();
                SetWindowTextW(hEdtNewLamp, g_CurrentNeedleAreaPresetName.c_str());
                SetFocus(hEdtNewLamp);
                InvalidateGearLampArea(hWnd);
                break;
            }
            if (g_DeletingLamp) {
                g_DeletingLamp = false;
                if (g_LampPresets.size() > 1) {
                    g_LampPresets.erase(std::remove_if(g_LampPresets.begin(), g_LampPresets.end(),
                        [](const LampProfile& p) { return p.name == g_CurrentLampPresetName; }), g_LampPresets.end());
                    g_CurrentLampPresetName = g_LampPresets[0].name;
                    {
                        LampProfile& clp = g_LampPresets[0];
                        g_TargetX = clp.targetX;
                        g_TargetY = clp.targetY;
                        g_TargetColor = clp.targetColor;
                        g_StartX = clp.startX;
                        g_StartY = clp.startY;
                        g_StartW = clp.startW;
                        g_StartH = clp.startH;
                        g_StartTemplate = clp.startTemplate;
                    }
                    SaveConfig();
                }
                UpdateUIValues();
                InvalidateGearLampArea(hWnd);
                break;
            }
            if (g_CreatingLamp) {
                wchar_t buf[128];
                GetWindowTextW(hEdtNewLamp, buf, 128);
                std::wstring name = NormalizeClassSortString(buf);
                if (!name.empty()) {
                    bool exists = false;
                    for (auto& p : g_LampPresets) if (_wcsicmp(p.name.c_str(), name.c_str()) == 0) exists = true;
                    if (!exists) {
                        g_LampPresets.push_back({ name, g_TargetX, g_TargetY, g_TargetColor, g_StartX, g_StartY, g_StartW, g_StartH, g_StartTemplate });
                        g_CurrentLampPresetName = name;
                        SaveConfig();
                    }
                }
                g_CreatingLamp = false;
                UpdateUIValues();
                InvalidateGearLampArea(hWnd);
                break;
            }
            if (g_RenamingLamp) {
                wchar_t buf[128];
                GetWindowTextW(hEdtNewLamp, buf, 128);
                std::wstring name = NormalizeClassSortString(buf);
                if (!name.empty() && name != g_CurrentLampPresetName) {
                    bool exists = false;
                    for (auto& lp : g_LampPresets) if (_wcsicmp(lp.name.c_str(), name.c_str()) == 0) exists = true;
                    if (!exists) {
                        for (auto& lp : g_LampPresets) {
                            if (lp.name == g_CurrentLampPresetName) { lp.name = name; break; }
                        }
                        g_CurrentLampPresetName = name;
                        SaveConfig();
                    }
                }
                g_RenamingLamp = false;
                UpdateUIValues();
                InvalidateGearLampArea(hWnd);
                break;
            }
            g_RenamingLamp = true;
            UpdateLayout();
            SetWindowTextW(hEdtNewLamp, g_CurrentLampPresetName.c_str());
            SetFocus(hEdtNewLamp);
            InvalidateGearLampArea(hWnd);
            break;
        }
        }
        break;
    }
    case WM_CLOSE:
        // A hosted Gear page may only be hidden on close, so commit edits here too.
        SyncUItoData(false, true);
        SaveConfig();
        SaveGearTimingSettings();
        if (g_hostWindow) { ShowWindow(hWnd, SW_HIDE); return 0; }
        break;
    case WM_DESTROY:
        timeEndPeriod(1);
        KillTimer(hWnd, GR_TIMER_UI_ANIMATION);
        g_modeAnimStart = 0;
        g_screenshotAnimStart = 0;
        // Always commit both shared timing controls before the window is torn down.
        SyncUItoData(false, true);
        SaveConfig();
        SaveGearTimingSettings();
        NeedleEngine::StopShifting();
        NeedleEngine::StopWorker();
        if (g_GearKeyboardHook) {
            UnhookWindowsHookEx(g_GearKeyboardHook);
            g_GearKeyboardHook = nullptr;
        }
        g_AppRunning = false;
        if (hBgBrush) DeleteObject(hBgBrush);
        if (hEditBgBrush) DeleteObject(hEditBgBrush);
        if (hFont) DeleteObject(hFont);
        if (hBoldFont) DeleteObject(hBoldFont);
        if (hSmallFont) DeleteObject(hSmallFont);
        if (hIconFont) DeleteObject(hIconFont);
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProcA(hWnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI ModuleMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show) {
    BOOL isAdmin = FALSE;
    HANDLE hToken = NULL;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION elevation;
        DWORD cbSize = sizeof(TOKEN_ELEVATION);
        if (GetTokenInformation(hToken, TokenElevation, &elevation, sizeof(elevation), &cbSize)) {
            isAdmin = elevation.TokenIsElevated;
        }
        CloseHandle(hToken);
    }
    if (!g_hostWindow && !isAdmin) {
        wchar_t szPath[MAX_PATH];
        wchar_t szDir[MAX_PATH];
        if (GetModuleFileNameW(NULL, szPath, MAX_PATH)) {
            GetCurrentDirectoryW(MAX_PATH, szDir);
            SHELLEXECUTEINFOW sei = { sizeof(sei) };
            sei.lpVerb = L"runas";
            sei.lpFile = szPath;
            sei.lpDirectory = szDir;
            sei.hwnd = NULL;
            sei.nShow = SW_NORMAL;
            typedef BOOL(WINAPI* PFN_ShellExecuteExW)(SHELLEXECUTEINFOW*);
            HMODULE hShell32 = LoadLibraryW(L"shell32.dll");
            if (hShell32) {
                PFN_ShellExecuteExW pShellExecuteExW = (PFN_ShellExecuteExW)GetProcAddress(hShell32, "ShellExecuteExW");
                if (pShellExecuteExW) {
                    pShellExecuteExW(&sei);
                }
                FreeLibrary(hShell32);
            }
        }
        return 0;
    }

    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    setlocale(LC_ALL, ".UTF8");
    LoadConfig();
    LoadNeedleGearConfig();
    // Re-apply selected Needle Gear preset and Needle Area preset independently at startup
    {
        NeedleGearPreset& savedGearNeedle = GetCurrentNeedleGearPreset();
        NeedleAreaPreset& savedAreaNeedle = GetCurrentNeedleAreaPreset();
        NeedleEngine::SetGearCount(savedGearNeedle.gearCount);
        NeedleEngine::SetThresholds(savedGearNeedle.thresholds);
        NeedleEngine::SetStartDelay(savedGearNeedle.startDelayMs);
        NeedleEngine::g_pressDurationMs = g_KeyHoldMinMs;
        NeedleEngine::SetShiftKey(g_GearShiftHotkey);
        savedAreaNeedle.pressDurationMs = g_KeyHoldMinMs;
        if (savedAreaNeedle.startW > 0 && savedAreaNeedle.startH > 0 &&
            savedAreaNeedle.startTemplate.size() == static_cast<size_t>(savedAreaNeedle.startW) * savedAreaNeedle.startH) {
            NeedleEngine::SetStartIndicator(savedAreaNeedle.startX, savedAreaNeedle.startY,
                savedAreaNeedle.startW, savedAreaNeedle.startH, savedAreaNeedle.startTemplate);
        }
        if (savedAreaNeedle.hasROI) {
            NeedleEngine::ConfigureROI(savedAreaNeedle.roiX, savedAreaNeedle.roiY);
            if(savedAreaNeedle.calibrationValid)
                NeedleEngine::RestoreCalibration(savedAreaNeedle.calibrationCx,savedAreaNeedle.calibrationCy,savedAreaNeedle.calibrationRadius,
                    savedAreaNeedle.calibrationZeroAngle,savedAreaNeedle.calibrationSweepSpan,savedAreaNeedle.calibrationSweepDir,
                    savedAreaNeedle.calibrationTickAngles);
        }
    }

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    hBgBrush = CreateSolidBrush(CLR_BG);

    WNDCLASSA wc = { 0 };
    wc.style = 0;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = hBgBrush;
    wc.lpszClassName = "StealthMacroClass";
    RegisterClassA(&wc);

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int spawnX = (screenW / 4) - (270 / 2);
    int spawnY = (screenH / 4) - (415 / 2);
    if (spawnX < 10) spawnX = 10;
    if (spawnY < 10) spawnY = 10;

    hMainWnd = CreateWindowExA(
        WND_EX_STYLE, wc.lpszClassName, "",
        WND_STYLE, 0, HOST_BAR_H, HOST_W, 415, g_hostWindow, NULL, hInst, NULL);
    g_moduleWindows[1] = hMainWnd;
    NeedleEngine::g_main = hMainWnd;
    // Begin screen capture only after the main window/message target exists.
    if (g_NeedleMode && GetCurrentNeedleAreaPreset().hasROI) NeedleEngine::StartWorker();

    if (!g_hostWindow) ApplyCaptureAffinity(hMainWnd);

    typedef HRESULT (WINAPI *pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE hDwm = LoadLibraryA("dwmapi.dll");
    if (hDwm) {
        pfnDwmSetWindowAttribute setAttr = (pfnDwmSetWindowAttribute)GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (setAttr) {
            DWORD preference = 2;
            setAttr(hMainWnd, 33, &preference, sizeof(preference));
        }
        FreeLibrary(hDwm);
    }

    UpdateUIValues();
    ShowWindow(hMainWnd, (!g_hostWindow || g_activeModule.load()==1) ? SW_SHOW : SW_HIDE);
    RedrawWindow(hMainWnd, nullptr, nullptr,
        RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_PAGE_READY, 1, 0);

    std::thread t(MacroThread);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    g_AppRunning = false;
    t.join();

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return 0;
}
} // namespace GearModule
