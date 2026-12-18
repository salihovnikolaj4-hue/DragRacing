#include "Clicker.h"

namespace ClickerModule {
// Автокликер.cpp
// Compile with: g++ -std=c++20 -O3 -flto=auto -march=native -s -mwindows "Автокликер.cpp" -o "Автокликер.exe" -luser32 -lgdi32 -ladvapi32 -lwinmm -lshell32 -lgdiplus -lole32 -luxtheme -static
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uxtheme.lib")

#ifndef CK_WDA_EXCLUDEFROMCAPTURE
#define CK_WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

// Styles from UI template
const DWORD WND_STYLE = WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
const DWORD WND_EX_STYLE = 0;

// Palette from UI template

#define CK_WM_USER_UPDATE_UI       (WM_USER + 1)
#define CK_WM_USER_TOGGLE_ENGINE   (WM_USER + 2)
#define CK_WM_USER_TOGGLE_VIS      (WM_USER + 3)
#define CK_WM_USER_SAVE_CONFIG     (WM_USER + 4)
#define CK_WM_USER_UPDATE_STATUS   (WM_USER + 5)


#define CK_ID_BTN_CLOSE         10
#define CK_ID_BTN_MINIMIZE      11

#define CK_ID_COMBO_PRESETS     100
#define CK_ID_BTN_ADD_PRESET    101
#define CK_ID_BTN_DEL_PRESET    102
#define CK_ID_BTN_REN_PRESET    103
#define CK_ID_EDIT_RENAME       104
#define CK_ID_BTN_OK_ACTION     105
#define CK_ID_BTN_CANCEL_ACTION 109
#define CK_ID_BTN_ADD_RULE      108

#define CK_RULE_ID_BASE         1000
#define CK_RULE_ID_STEP         10

extern HWND g_hwndMain;

struct Rule {
    std::atomic<UINT> triggerKey{0};
    std::atomic<UINT> targetKey{0};
    std::atomic<double> holdMinMs{50.0};
    std::atomic<double> holdMaxMs{50.0};
    std::atomic<double> intervalMinMs{50.0};
    std::atomic<double> intervalMaxMs{50.0};

    std::atomic<bool> threadRunning{false};
    std::atomic<bool> isFinished{true};
    std::thread worker;

    Rule() = default;
    ~Rule() { Stop(); }

    void Start();
    void Stop();
};

struct Preset {
    std::wstring name;
    std::vector<std::unique_ptr<Rule>> rules;
};

std::vector<Preset> g_presets;
int g_currentPresetIdx = 0;

UINT g_hkShowHide = VK_F4;
UINT g_hkEngine = VK_F6;
std::atomic<UINT> g_hkEngineShared{VK_F6};

std::atomic<bool> g_engineActive{false};
std::atomic<bool> g_keyStates[256]{false};
bool g_loadingUI = false;
// False when an existing ClickPreset.ini could not be fully and reliably parsed.
// In that state automatic saves must never replace the users original preset file.
bool g_clickConfigWriteAllowed = true;

enum class PresetMode { Normal, Create, Rename, Delete };
PresetMode g_presetMode = PresetMode::Normal;

BindTarget g_bindTarget = BindTarget::None;
Rule* g_bindRule = nullptr;

HWND g_hwndMain = NULL;
HWND g_hBtnClose = NULL, g_hBtnMinimize = NULL;
HWND g_hStatusLbl = NULL;
HWND g_hLblHint = NULL;

HWND g_hCombo, g_hBtnAddP, g_hBtnDelP, g_hBtnRenP;
HWND g_hEditRen, g_hStaticDelPrompt;
HWND g_hBtnOkAction, g_hBtnCancelAction;

HWND g_hLblShowHide, g_hValShowHide, g_hBtnShowHide;
HWND g_hLblEngine, g_hValEngine, g_hBtnEngine;
HWND g_hLblRule, g_hBtnAddRule;

std::vector<HWND> g_ruleUIControls;

HBRUSH hBgBrush = NULL;
HBRUSH hEditBgBrush = NULL;
HBRUSH hCardBrush = NULL;
HBRUSH hSubCardBrush = NULL;
HFONT hFont = NULL, hBoldFont = NULL, hSmallFont = NULL, hRuleArrowFont = NULL;
HFONT g_hHotkeyFont = NULL; // 17px hotkey label font owned by ClickerModule

HHOOK g_hKeyHook = NULL;
HHOOK g_hMouseHook = NULL;

WNDPROC g_OldEditProc = nullptr;
WNDPROC g_OldComboProc = nullptr;
WNDPROC g_OldButtonProc = nullptr;
HWND g_HoveredBtn = NULL;
HWND g_HoveredComboChevron = NULL;
bool g_ComboPresetOpen = false;

void ApplyStealth(HWND hwnd);
void RebuildUI();
void UpdateLabels();
void UpdateStatusDisplay();
void SetPresetMode(PresetMode mode);
std::wstring GetKeyName(UINT vk);
void SendKey(UINT vk, bool isUp);
template <typename F> void PreciseSleep(double ms, F&& cancelCond);
void RuleWorkerLoop(Rule* r);
void SwitchPreset(int newIndex);
void AddDefaultPreset();
void SaveConfig();
void LoadConfig();
std::wstring FormatDouble(double v);
std::string FormatDoubleA(double v);
void SyncUItoData();
bool IsEditFocused();
std::string W2S(const std::wstring& w);
std::wstring S2W(const std::string& s);
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

void ApplyStealth(HWND hwnd) {
    if (hwnd) ApplyCaptureAffinity(hwnd);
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

std::wstring FormatDouble(double v) {
    wchar_t buf[64];
    swprintf(buf, 64, L"%.2f", v);
    std::wstring s = buf;
    while (s.length() > 1 && s.back() == L'0') s.pop_back(); 
    if (s.back() == L'.') s.pop_back();                      
    return s;
}

std::string FormatDoubleA(double v) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s = buf;
    while (s.length() > 1 && s.back() == '0') s.pop_back(); 
    if (s.back() == '.') s.pop_back();                      
    return s;
}

bool TryParseRangeMs(const std::string& raw, double& outMin, double& outMax) {
    auto trim = [](std::string v) {
        size_t a = v.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return std::string{};
        size_t b = v.find_last_not_of(" \t\r\n");
        return v.substr(a, b - a + 1);
    };
    std::string s = trim(raw);
    if (s.empty()) return false;
    for (auto& c : s) if (c == ',') c = '.';
    auto parseOne = [&](const std::string& part, double& val) {
        std::string t = trim(part);
        if (t.empty()) return false;
        char* end = nullptr;
        val = std::strtod(t.c_str(), &end);
        return end != t.c_str() && *end == '\0' && std::isfinite(val) && val >= 0.0;
    };
    size_t dash = s.find('-');
    if (dash == std::string::npos) {
        if (!parseOne(s, outMin)) return false;
        outMax = outMin;
        return true;
    }
    if (s.find('-', dash + 1) != std::string::npos) return false;
    if (!parseOne(s.substr(0, dash), outMin) || !parseOne(s.substr(dash + 1), outMax))
        return false;
    if (outMax < outMin) std::swap(outMin, outMax);
    return true;
}

std::string FormatRangeA(double minV, double maxV) {
    if (std::abs(maxV - minV) < 1e-9) return FormatDoubleA(minV);
    return FormatDoubleA(minV) + "-" + FormatDoubleA(maxV);
}

double SampleRangeMs(double minV, double maxV) {
    if (maxV <= minV) return minV;
    static thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<double> dist(minV, maxV);
    return dist(gen);
}

// All modules resolve their data files through this one directory. Prefer a Config
// folder beside the executable, but fall back to the current user's LocalAppData
// when Windows denies write access (for example, when installed under Program Files).
std::filesystem::path GetClickConfigPath() {
    const std::filesystem::path configDir = GetSharedConfigDirW();
    if (configDir.empty()) return {};
    const std::filesystem::path newPath = configDir / L"ClickPreset.ini";
    std::error_code ec;
    const std::filesystem::path oldConfigPath = configDir / L"ClickConfig.ini";
    if (!std::filesystem::exists(newPath, ec) && std::filesystem::exists(oldConfigPath, ec)) {
        ec.clear();
        std::filesystem::copy_file(oldConfigPath, newPath, std::filesystem::copy_options::none, ec);
    }

    wchar_t exePath[32768]{};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
    if (len && len < std::size(exePath)) {
        const std::filesystem::path legacyPath = std::filesystem::path(exePath).parent_path() / L"click_config.ini";
        if (!std::filesystem::exists(newPath, ec) && std::filesystem::exists(legacyPath, ec)) {
            ec.clear();
            std::filesystem::copy_file(legacyPath, newPath, std::filesystem::copy_options::none, ec);
            if (!ec) std::filesystem::remove(legacyPath, ec);
        }
    }
    return newPath;
}

void SaveConfig() {
    if (g_loadingUI) return;
    const std::filesystem::path iniPath = GetClickConfigPath();
    if (iniPath.empty()) return;

    // If startup could not validate an existing file, do not serialize the
    // fallback in-memory Default preset over the users real preset collection.
    bool presetSaved = !g_clickConfigWriteAllowed;
    std::wstring activeName = L"Default";
    if (!g_presets.empty() && g_currentPresetIdx >= 0 && g_currentPresetIdx < (int)g_presets.size())
        activeName = g_presets[g_currentPresetIdx].name;

    if (g_clickConfigWriteAllowed) {
        if (g_presets.empty()) return;
        for (auto& p : g_presets) p.name = NormalizeClassPresetNameW(p.name);
        std::sort(g_presets.begin(), g_presets.end(), [](const Preset& a, const Preset& b) { return ComparePresetNamesW(a.name,b.name); });
        auto activeIt = std::find_if(g_presets.begin(), g_presets.end(), [&](const Preset& p){ return p.name == NormalizeClassPresetNameW(activeName); });
        g_currentPresetIdx = activeIt == g_presets.end() ? 0 : static_cast<int>(activeIt-g_presets.begin());
        activeName = g_presets[g_currentPresetIdx].name;

        std::ostringstream ss;
        for (const auto& p : g_presets) {
            ss << "Name = " << W2S(p.name) << "\n";
            ss << "RuleCount = " << p.rules.size() << "\n";
            for (size_t j=0; j<p.rules.size(); ++j) {
                const auto& r=p.rules[j];
                ss << "Rule" << (j+1) << "_Trig = " << r->triggerKey.load() << "\n";
                ss << "Rule" << (j+1) << "_Targ = " << r->targetKey.load() << "\n";
                ss << "Rule" << (j+1) << "_Hold = " << FormatRangeA(r->holdMinMs.load(), r->holdMaxMs.load()) << "\n";
                ss << "Rule" << (j+1) << "_Int = " << FormatRangeA(r->intervalMinMs.load(), r->intervalMaxMs.load()) << "\n";
            }
            ss << "\n";
        }
        const auto temp = iniPath.parent_path()/(iniPath.filename().wstring()+L".tmp");
        std::ofstream file(temp,std::ios::binary|std::ios::trunc);
        presetSaved=file.is_open();
        if(presetSaved){ file<<ss.str(); file.flush(); presetSaved=static_cast<bool>(file); }
        if (file.is_open()) {
            file.close();
            if (file.fail()) presetSaved=false;
        }
        if (presetSaved) {
            if (!MoveFileExW(temp.c_str(),iniPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
                DeleteFileW(temp.c_str());
                presetSaved=false;
            }
        } else {
            DeleteFileW(temp.c_str());
        }
    }

    const std::string activePresetName = W2S(activeName);
    const bool globalSaved=WriteGeneralIniSection("Global",{{"HideShowHotkey",std::to_string(g_hkShowHide)}});
    const bool generalSaved=WriteGeneralIniSection("Click",{{"LastClickPreset",activePresetName},{"EngineHotkey",std::to_string(g_hkEngine)}}) && globalSaved;
    if(g_clickConfigWriteAllowed && presetSaved && generalSaved){std::error_code ec;std::filesystem::remove(iniPath.parent_path()/L"ClickConfig.ini",ec);}
}
void LoadConfig() {
    g_loadingUI = true;
    g_clickConfigWriteAllowed = true;
    const std::filesystem::path iniPath = GetClickConfigPath();
    // Remove the auxiliary backup file created by older builds; only
    // ClickPreset.ini is used for Click preset persistence.
    if (!iniPath.empty()) {
        std::error_code obsoleteBackupEc;
        std::filesystem::remove(iniPath.parent_path() / L"ClickPreset_backup.ini", obsoleteBackupEc);
    }
    std::error_code configExistsEc;
    const bool configFileExisted = !iniPath.empty() && std::filesystem::exists(iniPath, configExistsEc) && !configExistsEc;
    const bool configFileStatusUncertain = static_cast<bool>(configExistsEc);
    std::ifstream file(iniPath, std::ios::binary);

    g_presets.clear();
    g_currentPresetIdx = 0;
    g_hkShowHide = VK_F4;
    g_hkEngine = VK_F6;
    g_hkEngineShared.store(g_hkEngine, std::memory_order_relaxed);

    if (!file.is_open()) {
        for (const auto& kv : ReadGeneralIniSection("Global")) {
            if (kv.first == "HideShowHotkey") {
                try { const UINT v = static_cast<UINT>(std::stoul(kv.second)); if (v) g_hkShowHide = v; } catch (...) {}
            }
        }
        for (const auto& kv : ReadGeneralIniSection("Click")) {
            if (kv.first == "EngineHotkey") {
                try { const UINT v = static_cast<UINT>(std::stoul(kv.second)); if (v) g_hkEngine = v; } catch (...) {}
            }
        }
        if (g_hkShowHide == 0) g_hkShowHide = VK_F4;
        g_hkEngineShared.store(g_hkEngine, std::memory_order_relaxed);
        AddDefaultPreset();
        g_loadingUI = false;
        // An existing but unreadable file is protected from all automatic saves.
        g_clickConfigWriteAllowed = !configFileExisted && !configFileStatusUncertain;
        if (!configFileExisted && !configFileStatusUncertain) SaveConfig();
        return;
    }

    std::string line;
    Preset current;
    bool haveCurrent=false;
    bool legacyGeneral=false;
    bool legacyClickRuleIndex=false;
    size_t declaredPresetCount = 0;
    bool parseHadError = false;
    bool currentHasRuleCount = false;
    size_t currentExpectedRuleCount = 0;
    std::vector<unsigned char> currentRuleFields;
    auto finishCurrent=[&](){
        if(haveCurrent){
            if (currentHasRuleCount) {
                if (current.rules.size() != currentExpectedRuleCount || currentRuleFields.size() != currentExpectedRuleCount)
                    parseHadError = true;
                for (size_t i = 0; i < currentRuleFields.size(); ++i)
                    if (currentRuleFields[i] != 0x0F) parseHadError = true;
            }
            current.name=NormalizeClassPresetNameW(current.name.empty()?L"Default":current.name);
            g_presets.push_back(std::move(current));
            current=Preset{}; haveCurrent=false;
            currentHasRuleCount=false; currentExpectedRuleCount=0; currentRuleFields.clear();
        }
    };
    while(std::getline(file,line)){
        while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();
        auto trim=[](std::string& v){size_t a=v.find_first_not_of(" \t");if(a==std::string::npos){v.clear();return;}size_t b=v.find_last_not_of(" \t");v=v.substr(a,b-a+1);};
        trim(line); if(line.empty()||line[0]==';'||line[0]=='#')continue;
        if(line.front()=='['&&line.back()==']') {
            finishCurrent();
            const std::string sectionName=line.substr(1,line.size()-2);
            legacyGeneral=(sectionName=="General");
            if(sectionName.rfind("Preset_",0)==0 && sectionName!="PresetNames") { ++declaredPresetCount; legacyGeneral=false; legacyClickRuleIndex=true; current=Preset{}; current.name=NormalizeClassPresetNameW(S2W(sectionName.substr(7))); haveCurrent=true; currentHasRuleCount=false; currentExpectedRuleCount=0; currentRuleFields.clear(); if(current.name.empty()) parseHadError=true; }
            continue;
        } // legacy section boundary
        size_t eq=line.find('='); if(eq==std::string::npos)continue;
        std::string key=line.substr(0,eq),val=line.substr(eq+1);trim(key);trim(val);
        if(legacyGeneral){try{if(key=="ActivePreset")g_currentPresetIdx=std::stoi(val);else if(key=="EngineHotkey")g_hkEngine=(UINT)std::stoul(val);}catch(...){}continue;}
        if(key=="Name") { finishCurrent(); ++declaredPresetCount; current=Preset{}; current.name=NormalizeClassPresetNameW(S2W(val)); haveCurrent=true; currentHasRuleCount=false; currentExpectedRuleCount=0; currentRuleFields.clear(); legacyGeneral=false; legacyClickRuleIndex=false; if(current.name.empty()) parseHadError=true; continue; }
        if(!haveCurrent) continue;
        // Current ClickPreset.ini format numbers rules from 1 (Rule1_Trig, ...).
        // RuleCount only pre-allocates that many entries; it must NOT switch to
        // the legacy zero-based indexing used by [Preset_<name>] sections.
        if(key=="Rules"||key=="RuleCount") {
            try {
                size_t n=std::stoul(val);
                if(n<=1000) {
                    if (currentHasRuleCount && currentExpectedRuleCount != n) parseHadError=true;
                    if (current.rules.size() > n) parseHadError=true;
                    currentHasRuleCount=true;
                    currentExpectedRuleCount=n;
                    while(current.rules.size()<n) current.rules.push_back(std::make_unique<Rule>());
                    currentRuleFields.resize(n, 0);
                } else parseHadError=true;
            } catch(...) { parseHadError=true; }
            continue;
        }
        if(key.rfind("Rule",0)==0){
            size_t us=key.find('_'); if(us==std::string::npos)continue;
            try {
                int idx=std::stoi(key.substr(4,us-4));
                if(idx>=0 && idx<1000){
                    int slot=legacyClickRuleIndex?idx:idx-1;
                    if(slot<0){parseHadError=true;continue;}
                    while((int)current.rules.size()<=slot) current.rules.push_back(std::make_unique<Rule>());
                    if (currentHasRuleCount && (size_t)slot >= currentExpectedRuleCount) parseHadError=true;
                    if (currentRuleFields.size() <= (size_t)slot) currentRuleFields.resize((size_t)slot + 1, 0);
                    auto& r=current.rules[slot];
                    std::string field=key.substr(us+1);
                    if(field=="Trig"){r->triggerKey=(UINT)std::stoul(val);currentRuleFields[slot]|=0x01;}
                    else if(field=="Targ"){r->targetKey=(UINT)std::stoul(val);currentRuleFields[slot]|=0x02;}
                    else if(field=="Hold"){double mn=0.0,mx=0.0;if(TryParseRangeMs(val,mn,mx)){r->holdMinMs=mn;r->holdMaxMs=mx;currentRuleFields[slot]|=0x04;}else parseHadError=true;}
                    else if(field=="Int"){double mn=0.0,mx=0.0;if(TryParseRangeMs(val,mn,mx)){r->intervalMinMs=mn;r->intervalMaxMs=mx;currentRuleFields[slot]|=0x08;}else parseHadError=true;}
                    else parseHadError=true;
                } else parseHadError=true;
            }catch(...){parseHadError=true;}
        }
    }
    finishCurrent();
    // New shared settings take precedence; legacy [General] values are read above
    // only as a migration fallback.
    std::wstring desiredClickPreset;
    for (const auto& kv : ReadGeneralIniSection("Global")) {
        try { if (kv.first == "HideShowHotkey") g_hkShowHide = static_cast<UINT>(std::stoul(kv.second)); } catch (...) {}
    }
    for (const auto& kv : ReadGeneralIniSection("Click")) {
        try {
            if (kv.first == "LastClickPreset" || kv.first == "ActivePresetName") desiredClickPreset = NormalizeClassPresetNameW(S2W(kv.second));
            else if (kv.first == "ActivePreset") g_currentPresetIdx = std::stoi(kv.second); // legacy migration
            else if (kv.first == "EngineHotkey") g_hkEngine = static_cast<UINT>(std::stoul(kv.second));
        } catch (...) {}
    }

    if (g_hkShowHide == 0) g_hkShowHide = VK_F4;
    // An existing but unrecognized/empty file is not evidence that the user
    // has no presets. Keep its bytes intact instead of silently replacing it.
    const bool parsedPresetFile = !file.bad() && !parseHadError && !g_presets.empty() && declaredPresetCount == g_presets.size();
    g_clickConfigWriteAllowed = parsedPresetFile || (!configFileExisted && !configFileStatusUncertain);
    if (!parsedPresetFile) AddDefaultPreset();
    const int legacyActivePresetIndex = g_currentPresetIdx;
    std::wstring legacyActivePresetName;
    if (legacyActivePresetIndex >= 0 && legacyActivePresetIndex < (int)g_presets.size())
        legacyActivePresetName = g_presets[legacyActivePresetIndex].name;
    std::sort(g_presets.begin(), g_presets.end(), [](const Preset& a, const Preset& b) {
        return ComparePresetNamesW(a.name, b.name);
    });
    if (desiredClickPreset.empty()) desiredClickPreset = legacyActivePresetName;
    if (!desiredClickPreset.empty()) {
        auto it = std::find_if(g_presets.begin(), g_presets.end(), [&](const Preset& p) { return p.name == desiredClickPreset; });
        if (it != g_presets.end()) g_currentPresetIdx = static_cast<int>(it - g_presets.begin());
    }
    if (g_currentPresetIdx < 0 || g_currentPresetIdx >= (int)g_presets.size()) g_currentPresetIdx = 0;
    g_loadingUI = false;
    g_hkEngineShared.store(g_hkEngine, std::memory_order_relaxed);
    // Do not rewrite a users file just because it was loaded. This avoids
    // destructive startup normalization and protects any file that failed
    // strict parsing. A new file is created only when none existed.
    if (!configFileExisted && !configFileStatusUncertain) SaveConfig();
}

template <typename F>
void PreciseSleep(double ms, F&& cancelCond) {
    if (ms <= 0.0) return;
    static double frequency = 0.0;
    if (frequency == 0.0) {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        frequency = (double)freq.QuadPart / 1000.0;
    }
    
    LARGE_INTEGER start, current;
    QueryPerformanceCounter(&start);
    LONGLONG target = start.QuadPart + (LONGLONG)(ms * frequency);

    do {
        if (cancelCond()) return;
        QueryPerformanceCounter(&current);
        double remainingMs = (target - current.QuadPart) / frequency;
        
        if (remainingMs > 15.0) {
            Sleep(1);
        } else {
            YieldProcessor();
        }
    } while (current.QuadPart < target);
}

void Rule::Start() {
    if (threadRunning) return;
    threadRunning = true;
    isFinished = false;
    worker = std::thread(RuleWorkerLoop, this);
}

void Rule::Stop() {
    threadRunning = false;
    if (worker.joinable()) {
        if (g_hwndMain && GetCurrentThreadId() == GetWindowThreadProcessId(g_hwndMain, NULL)) {
            MSG msg;
            while (!isFinished.load(std::memory_order_relaxed)) {
                if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                } else {
                    Sleep(1);
                }
            }
        }
        worker.join();
    }
}

void RuleWorkerLoop(Rule* r) {
    r->isFinished.store(false, std::memory_order_relaxed);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    
    while (r->threadRunning.load(std::memory_order_relaxed)) {
        UINT trig = r->triggerKey.load(std::memory_order_relaxed);
        UINT targ = r->targetKey.load(std::memory_order_relaxed);
        
        if (g_engineActive.load(std::memory_order_relaxed) && trig != 0 && targ != 0 && g_keyStates[trig].load(std::memory_order_relaxed)) {
            SendKey(targ, false); 
            
            const double hold = SampleRangeMs(r->holdMinMs.load(std::memory_order_relaxed), r->holdMaxMs.load(std::memory_order_relaxed));
            PreciseSleep(hold, [&]() {
                return !g_engineActive.load(std::memory_order_relaxed) || !g_keyStates[trig].load(std::memory_order_relaxed) || !r->threadRunning.load(std::memory_order_relaxed);
            });
            
            if (!r->threadRunning.load(std::memory_order_relaxed)) {
                SendKey(targ, true);
                break;
            }

            SendKey(targ, true); 

            const double interval = SampleRangeMs(r->intervalMinMs.load(std::memory_order_relaxed), r->intervalMaxMs.load(std::memory_order_relaxed));
            PreciseSleep(interval, [&]() {
                return !r->threadRunning.load(std::memory_order_relaxed) || !g_engineActive.load(std::memory_order_relaxed); 
            });
        } else {
            Sleep(1);
        }
    }
    r->isFinished.store(true, std::memory_order_relaxed);
}

void SendKey(UINT vk, bool isUp) {
    if (vk == 0) return;
    INPUT input = {0};
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2) {
        input.type = INPUT_MOUSE;
        if (vk == VK_LBUTTON) input.mi.dwFlags = isUp ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN;
        else if (vk == VK_RBUTTON) input.mi.dwFlags = isUp ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN;
        else if (vk == VK_MBUTTON) input.mi.dwFlags = isUp ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN;
        else if (vk == VK_XBUTTON1) {
            input.mi.dwFlags = isUp ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
            input.mi.mouseData = XBUTTON1;
        }
        else if (vk == VK_XBUTTON2) {
            input.mi.dwFlags = isUp ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
            input.mi.mouseData = XBUTTON2;
        }
    } else {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = vk;
        input.ki.wScan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        input.ki.dwFlags = KEYEVENTF_SCANCODE | (isUp ? KEYEVENTF_KEYUP : 0);
        switch (vk) {
            case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
            case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
            case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
                input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
                break;
        }
    }
    SendInput(1, &input, sizeof(INPUT));
}

bool IsEditFocused() {
    HWND hFocus = GetFocus();
    if (!hFocus) return false;
    wchar_t clsName[32] = {0};
    GetClassNameW(hFocus, clsName, 32);
    return (_wcsicmp(clsName, L"Edit") == 0);
}

void ApplyBinding(UINT vk) {
    if (g_bindTarget == BindTarget::GlobalShowHide) g_hkShowHide = vk;
    else if (g_bindTarget == BindTarget::GlobalEngine) {
        g_hkEngine = vk;
        g_hkEngineShared.store(vk, std::memory_order_relaxed);
    }
    else if (g_bindTarget == BindTarget::RuleTrigger && g_bindRule) g_bindRule->triggerKey = vk;
    else if (g_bindTarget == BindTarget::RuleAction && g_bindRule) g_bindRule->targetKey = vk;
    
    g_bindTarget = BindTarget::None;
    g_bindRule = nullptr;
    
    SaveConfig();
    UpdateLabels();
    if (g_hostWindow && g_moduleWindows[1] && IsWindow(g_moduleWindows[1]))
        PostMessageW(g_moduleWindows[1], HOST_WM_REFRESH_SETTINGS, 0, 0);
}

LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        KBDLLHOOKSTRUCT* p = (KBDLLHOOKSTRUCT*)lParam;
        if (!(p->flags & LLKHF_INJECTED)) {
            bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            UINT vk = p->vkCode & 0xFF;

            if (g_bindTarget != BindTarget::None) {
                if (isDown) {
                    ApplyBinding(p->vkCode);
                    return 1;
                }
            } else if (IsEditFocused()) {
                g_keyStates[vk] = false;
            } else {
                const bool wasDown = g_keyStates[vk].exchange(isDown, std::memory_order_relaxed);
                if (isDown && !wasDown) {
                    if (g_hkShowHide != 0 && p->vkCode == g_hkShowHide) {
                        if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_TOGGLE_VISIBILITY, 0, 0);
                        else PostMessage(g_hwndMain, CK_WM_USER_TOGGLE_VIS, 0, 0);
                    } else if (p->vkCode == g_hkEngine) {
                        PostMessage(g_hwndMain, CK_WM_USER_TOGGLE_ENGINE, 0, 0);
                    }
                }
            }
        }
    }
    return CallNextHookEx(g_hKeyHook, nCode, wParam, lParam);
}

LRESULT CALLBACK MouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        MSLLHOOKSTRUCT* p = (MSLLHOOKSTRUCT*)lParam;
        if (!(p->flags & LLMHF_INJECTED)) {
            UINT vk = 0;
            bool isDown = false;
            switch (wParam) {
                case WM_LBUTTONDOWN: vk = VK_LBUTTON; isDown = true; break;
                case WM_LBUTTONUP:   vk = VK_LBUTTON; isDown = false; break;
                case WM_RBUTTONDOWN: vk = VK_RBUTTON; isDown = true; break;
                case WM_RBUTTONUP:   vk = VK_RBUTTON; isDown = false; break;
                case WM_MBUTTONDOWN: vk = VK_MBUTTON; isDown = true; break;
                case WM_MBUTTONUP:   vk = VK_MBUTTON; isDown = false; break;
                case WM_XBUTTONDOWN: 
                    vk = (GET_XBUTTON_WPARAM(p->mouseData) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
                    isDown = true; break;
                case WM_XBUTTONUP:   
                    vk = (GET_XBUTTON_WPARAM(p->mouseData) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
                    isDown = false; break;
            }
            if (vk != 0) {
                if (g_bindTarget != BindTarget::None) {
                    if (isDown) {
                        ApplyBinding(vk);
                        return 1;
                    }
                } else if (IsEditFocused()) {
                    g_keyStates[vk] = false;
                } else {
                    g_keyStates[vk] = isDown;
                }
            }
        }
    }
    return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
}

std::wstring GetKeyName(UINT vk) {
    if (vk == 0) return L"None";
    if (vk == VK_LBUTTON) return L"Left Click";
    if (vk == VK_RBUTTON) return L"Right Click";
    if (vk == VK_MBUTTON) return L"Middle Click";
    if (vk == VK_XBUTTON1) return L"Mouse X1";
    if (vk == VK_XBUTTON2) return L"Mouse X2";
    
    UINT scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    switch (vk) {
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
            scanCode |= KF_EXTENDED; break;
    }
    wchar_t name[64] = {0};
    if (GetKeyNameTextW(scanCode << 16, name, 64) > 0) {
        return std::wstring(name);
    }
    return L"VK_" + std::to_wstring(vk);
}

bool IsAdmin() {
    BOOL bIsAdmin = FALSE;
    PSID pAdmins;
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&NtAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &pAdmins)) {
        CheckTokenMembership(NULL, pAdmins, &bIsAdmin);
        FreeSid(pAdmins);
    }
    return bIsAdmin == TRUE;
}

// ======================== GDI+ Custom UI Helpers ========================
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

void DrawGdiplusButton(LPDRAWITEMSTRUCT lpdis) {
    HDC hdc = lpdis->hDC;
    RECT rc = lpdis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    bool isPressed = (lpdis->itemState & ODS_SELECTED);
    bool isHovered = (g_HoveredBtn == lpdis->hwndItem);
    bool isIconOnly = (lpdis->hwndItem == g_hBtnClose || lpdis->hwndItem == g_hBtnMinimize);

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

    const int btnCtlId = (int)GetWindowLongPtr(lpdis->hwndItem, GWLP_ID);
    const bool inRuleSubCard = (btnCtlId >= CK_RULE_ID_BASE);
    Gdiplus::Color surfCol = inRuleSubCard
        ? (g_ugTheme.dark ? Gdiplus::Color(255, 20, 20, 23) : Gdiplus::Color(255, 244, 244, 248))
        : UgColor(UG_CLR_CARD);
    Gdiplus::SolidBrush bgBrush(surfCol);
    g.FillRectangle(&bgBrush, 0, 0, w, h);

    if (isIconOnly) {
        Gdiplus::Color iconColor;
        if (lpdis->hwndItem == g_hBtnClose) {
            if (isPressed) {
                iconColor = g_ugTheme.icon[2];
            } else if (isHovered) {
                iconColor = g_ugTheme.textStrongC; // ярко-белый при наведении
            } else {
                iconColor = g_ugTheme.icon[0];
            }
        } else {
            iconColor = isPressed ? g_ugTheme.icon[2] :
                (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0]);
        }

        Gdiplus::Pen iconPen(iconColor, 1.8f);
        iconPen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        iconPen.SetLineJoin(Gdiplus::LineJoinRound);
        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        if (lpdis->hwndItem == g_hBtnMinimize) {
            g.DrawLine(&iconPen, cx - 4.5f, cy, cx + 4.5f, cy);
        } else {
            g.DrawLine(&iconPen, cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f);
            g.DrawLine(&iconPen, cx - 4.0f, cy + 4.0f, cx + 4.0f, cy - 4.0f);
        }
        return;
    }

    float radius = (h >= 28) ? 8.0f : ((h <= 20) ? 3.0f : 5.0f);
    const bool isGhostIcon = (lpdis->hwndItem == g_hBtnAddP || lpdis->hwndItem == g_hBtnDelP || lpdis->hwndItem == g_hBtnRenP ||
                              lpdis->hwndItem == g_hBtnOkAction || lpdis->hwndItem == g_hBtnCancelAction ||
                              (btnCtlId >= CK_RULE_ID_BASE && ((btnCtlId - CK_RULE_ID_BASE) % CK_RULE_ID_STEP == 4)));
    UgDrawMatteButton(g, 0.0f, 0.0f, (float)w, (float)h, radius, isHovered, isPressed, (lpdis->itemState & ODS_DISABLED) != 0, isGhostIcon);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isHovered ? g_ugTheme.textStrong : CLR_BTN_TEXT);

    bool isPresetAction = (g_presetMode != PresetMode::Normal);
    bool drawCheckmark = (isPresetAction && lpdis->hwndItem == g_hBtnOkAction);
    bool drawCancelCross = (isPresetAction && lpdis->hwndItem == g_hBtnCancelAction);

    int ctlId = (int)GetWindowLongPtr(lpdis->hwndItem, GWLP_ID);
    bool isRuleDelBtn = (ctlId >= CK_RULE_ID_BASE && ((ctlId - CK_RULE_ID_BASE) % CK_RULE_ID_STEP == 4));

    if (drawCheckmark) {
        Gdiplus::Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        Gdiplus::Pen pen(col, 2.0f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        g.DrawLine(&pen, cx - 5.0f, cy, cx - 1.5f, cy + 4.0f);
        g.DrawLine(&pen, cx - 1.5f, cy + 4.0f, cx + 5.5f, cy - 4.5f);
        return;
    } else if (drawCancelCross || isRuleDelBtn) {
        Gdiplus::Color col = isHovered ? g_ugTheme.textStrongC : g_ugTheme.textC;
        const bool actionCross = drawCancelCross;
        Gdiplus::Pen pen(col, actionCross ? 2.0f : 1.35f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        float cx = (float)w / 2.0f;
        float cy = (float)h / 2.0f;
        float sz = actionCross ? 4.5f : 3.8f;
        g.DrawLine(&pen, cx - sz, cy - sz, cx + sz, cy + sz);
        g.DrawLine(&pen, cx - sz, cy + sz, cx + sz, cy - sz);
        return;
    }

    const bool isTrashBtn  = (!isPresetAction && lpdis->hwndItem == g_hBtnDelP);
    const bool isPlusBtn   = (!isPresetAction && lpdis->hwndItem == g_hBtnAddP);
    const bool isPencilBtn = (!isPresetAction && lpdis->hwndItem == g_hBtnRenP);
    if (isTrashBtn || isPlusBtn || isPencilBtn) {
        const bool isDis = (lpdis->itemState & ODS_DISABLED) != 0;
        Gdiplus::Color icCol = isDis ? g_ugTheme.dimC :
            (isTrashBtn && isHovered ? UgColor(g_ugTheme.danger) :
            (isPressed ? g_ugTheme.icon[2] : (isHovered ? g_ugTheme.textStrongC : g_ugTheme.icon[0])));
        if (isTrashBtn)      UgDrawTrashIcon(g, (float)w, (float)h, icCol);
        else if (isPlusBtn)  UgDrawPlusIcon(g, (float)w, (float)h, icCol);
        else                 UgDrawPencilIcon(g, (float)w, (float)h, icCol);
        return;
    }

    wchar_t btnText[128] = { 0 };
    GetWindowTextW(lpdis->hwndItem, btnText, 128);
    HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
    DrawTextW(hdc, btnText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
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

    const wchar_t* chev = (g_ComboPresetOpen || UgIsDropdownOpen(hWnd)) ? L"\x25B2" : L"\x25BC";
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, isChevronHovered ? g_ugTheme.textStrong : CLR_TEXT_MUTED);
    HFONT oldFont = (HFONT)SelectObject(hdc, hSmallFont);
    RECT arrowRc = { w - btnWidth, 0, w, pillH };
    DrawTextW(hdc, chev, -1, &arrowRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

static LRESULT CALLBACK RuleArrowSubclassProc(
    HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR refData) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC screenDC = BeginPaint(hWnd, &ps);
        RECT rc{};
        GetClientRect(hWnd, &rc);
        const int w = std::max<LONG>(1, rc.right - rc.left);
        const int h = std::max<LONG>(1, rc.bottom - rc.top);

        HDC memDC = CreateCompatibleDC(screenDC);
        HBITMAP memBmp = memDC ? CreateCompatibleBitmap(screenDC, w, h) : nullptr;
        if (memDC && memBmp) {
            HGDIOBJ oldBmp = SelectObject(memDC, memBmp);
            {
                Gdiplus::Graphics g(memDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::SolidBrush bgBr(g_ugTheme.dark ? Gdiplus::Color(255, 20, 20, 23) : Gdiplus::Color(255, 244, 244, 248));
                g.FillRectangle(&bgBr, 0, 0, w, h);

                Gdiplus::Pen pen(g_ugTheme.mutedC, 1.50f);
                pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                pen.SetLineJoin(Gdiplus::LineJoinRound);
                const float cx = w * 0.5f;
                const float cy = h * 0.5f;
                Gdiplus::GraphicsPath ch;
                ch.AddLine(cx - 2.3f, cy - 4.2f, cx + 2.3f, cy);
                ch.AddLine(cx + 2.3f, cy, cx - 2.3f, cy + 4.2f);
                g.DrawPath(&pen, &ch);
            }

            BitBlt(screenDC, ps.rcPaint.left, ps.rcPaint.top,
                ps.rcPaint.right - ps.rcPaint.left,
                ps.rcPaint.bottom - ps.rcPaint.top,
                memDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            SelectObject(memDC, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDC);
        } else {
            if (memBmp) DeleteObject(memBmp);
            if (memDC) DeleteDC(memDC);
        }
        EndPaint(hWnd, &ps);
        return 0;
    }
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hWnd, RuleArrowSubclassProc, subclassId);
    return DefSubclassProc(hWnd, msg, wParam, lParam);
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
    if (oldProc) {
        return CallWindowProcW(oldProc, hWnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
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

LRESULT CALLBACK EditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SETCURSOR) {
        SetCursor(LoadCursor(NULL, IDC_ARROW));
        return TRUE;
    }
    if (msg == WM_NCPAINT) {
        return 0;
    }
    if (msg == WM_SETFOCUS) {
        for (int i = 0; i < 256; ++i) g_keyStates[i] = false;
    }
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN) {
            if (hWnd == g_hEditRen) {
                SendMessageW(g_hwndMain, WM_COMMAND, CK_ID_BTN_OK_ACTION, 0);
                return 0;
            }
            SetFocus(g_hwndMain);
            SyncUItoData();
            return 0;
        } else if (wParam == VK_ESCAPE) {
            if (hWnd == g_hEditRen) {
                SendMessageW(g_hwndMain, WM_COMMAND, CK_ID_BTN_CANCEL_ACTION, 0);
                return 0;
            }
            SetFocus(g_hwndMain);
            SyncUItoData();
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

void SyncUItoData() {
    if (g_presets.empty() || g_currentPresetIdx >= (int)g_presets.size()) return;
    auto& preset = g_presets[g_currentPresetIdx];
    
    bool changed = false;
    for (size_t i = 0; i < preset.rules.size(); ++i) {
        int baseId = CK_RULE_ID_BASE + (i * CK_RULE_ID_STEP);
        HWND hHold = GetDlgItem(g_hwndMain, baseId + 2);
        HWND hInt = GetDlgItem(g_hwndMain, baseId + 3);
        
        if (hHold) {
            char buf[64];
            GetWindowTextA(hHold, buf, 64);
            double mn = 0.0, mx = 0.0;
            if (TryParseRangeMs(buf, mn, mx)) {
                if (preset.rules[i]->holdMinMs.load() != mn || preset.rules[i]->holdMaxMs.load() != mx) {
                    preset.rules[i]->holdMinMs.store(mn);
                    preset.rules[i]->holdMaxMs.store(mx);
                    changed = true;
                }
            }
        }
        
        if (hInt) {
            char buf[64];
            GetWindowTextA(hInt, buf, 64);
            double mn = 0.0, mx = 0.0;
            if (TryParseRangeMs(buf, mn, mx)) {
                if (preset.rules[i]->intervalMinMs.load() != mn || preset.rules[i]->intervalMaxMs.load() != mx) {
                    preset.rules[i]->intervalMinMs.store(mn);
                    preset.rules[i]->intervalMaxMs.store(mx);
                    changed = true;
                }
            }
        }
    }
    
    if (changed) {
        SaveConfig();
    }
}

void InvalidateClickPresetArea() {
    RECT rc{ 16, 80, 304, 130 };
    RedrawWindow(g_hwndMain, &rc, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
}

void SetPresetMode(PresetMode mode) {
    g_presetMode = mode;
    // The preset EDIT keeps its creation rectangle in every mode. Mode changes only show/hide it.
    if (mode == PresetMode::Normal) {
        SetControlVisible(g_hEditRen, false);
        SetControlVisible(g_hStaticDelPrompt, false);
        SetControlVisible(g_hBtnOkAction, false);
        SetControlVisible(g_hBtnCancelAction, false);

        SetControlVisible(g_hCombo, true);
        SetControlVisible(g_hBtnAddP, true);
        SetControlVisible(g_hBtnDelP, true);
        SetControlVisible(g_hBtnRenP, true);
    } else {
        SetControlVisible(g_hCombo, false);
        SetControlVisible(g_hBtnAddP, false);
        SetControlVisible(g_hBtnDelP, false);
        SetControlVisible(g_hBtnRenP, false);

        SetControlVisible(g_hBtnOkAction, true);
        SetControlVisible(g_hBtnCancelAction, true);

        if (mode == PresetMode::Create) {
            SetControlVisible(g_hStaticDelPrompt, false);
            SetWindowTextW(g_hEditRen, L"");
            SendMessageW(g_hEditRen, EM_SETSEL, 0, -1);
            SetControlVisible(g_hEditRen, true);
            SetFocus(g_hEditRen);
        } else if (mode == PresetMode::Rename) {
            SetControlVisible(g_hStaticDelPrompt, false);
            if (!g_presets.empty()) {
                SetWindowTextW(g_hEditRen, g_presets[g_currentPresetIdx].name.c_str());
            }
            int len = GetWindowTextLengthW(g_hEditRen);
            SendMessageW(g_hEditRen, EM_SETSEL, len, len);
            SetControlVisible(g_hEditRen, true);
            SetFocus(g_hEditRen);
        } else if (mode == PresetMode::Delete) {
            SetControlVisible(g_hEditRen, false);
            std::wstring targetName;
            if (!g_presets.empty() && g_currentPresetIdx >= 0 && g_currentPresetIdx < (int)g_presets.size()) {
                targetName = g_presets[g_currentPresetIdx].name;
            }
            std::wstring prompt = L"Delete \"" + targetName + L"\"?";
            SetWindowTextW(g_hStaticDelPrompt, prompt.c_str());
            SetControlVisible(g_hStaticDelPrompt, true);
            SetFocus(g_hBtnCancelAction);
        }
    }
    InvalidateClickPresetArea();
}

void SyncClickPresetCombo() {
    if (g_presets.empty()) return;
    std::wstring activeName = g_presets[g_currentPresetIdx].name;
    std::sort(g_presets.begin(), g_presets.end(), [](const Preset& a, const Preset& b) {
        return ComparePresetNamesW(a.name, b.name);
    });
    for (size_t i = 0; i < g_presets.size(); ++i) {
        if (g_presets[i].name == activeName) {
            g_currentPresetIdx = static_cast<int>(i);
            break;
        }
    }
    std::vector<std::wstring> names;
    names.reserve(g_presets.size());
    for (const auto& preset : g_presets) names.push_back(preset.name);
    SyncComboItems(g_hCombo, names, g_currentPresetIdx);
}

void RebuildUI() {
    g_loadingUI = true;
    RECT oldClient{};
    if (g_hwndMain) GetClientRect(g_hwndMain, &oldClient);
    if (g_hwndMain) SendMessageW(g_hwndMain, WM_SETREDRAW, FALSE, 0);
    for (HWND h : g_ruleUIControls) DestroyWindow(h);
    g_ruleUIControls.clear();

    if (g_presets.empty()) {
        g_loadingUI = false;
        if (g_hwndMain) {
            SendMessageW(g_hwndMain, WM_SETREDRAW, TRUE, 0);
            RECT dirty{ 0, UgUi::NextCardTop - 8, std::max<LONG>(oldClient.right, HOST_W), std::max(oldClient.bottom, 236L) };
            RedrawWindow(g_hwndMain, &dirty, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
        }
        return;
    }

    SyncClickPresetCombo();
    auto& preset = g_presets[g_currentPresetIdx];

    // Rule blocks live inside the "Rules" card: 98 px tall, 8 px apart, on the 8 px grid.
    //   row 1: [trigger] > [target] [x]      row 2: Hold [..] Int [..]
    const int startY = UgUi::NextCardTop + 17 + UgUi::RowH + UgUi::Gap;   // 211
    const int blockStep = 106;
    int i = 0;
    for (auto& r : preset.rules) {
        const int top = startY + (i * blockStep);
        const int row1 = top + 13;
        const int row2 = row1 + 40;
        int baseId = CK_RULE_ID_BASE + (i * CK_RULE_ID_STEP);

        HWND hTrig = CreateWindowW(L"BUTTON", GetKeyName(r->triggerKey).c_str(), WS_CHILD | BS_OWNERDRAW, 46, row1, 78, 32, g_hwndMain, (HMENU)(UINT_PTR)baseId, NULL, NULL);
        HWND hArrow = CreateWindowExW(0, L"STATIC", L"›", WS_CHILD | SS_CENTER | SS_CENTERIMAGE, 132, row1, 16, 32, g_hwndMain, NULL, NULL, NULL);
        if (hArrow) SetWindowSubclass(hArrow, RuleArrowSubclassProc, 1, 0);
        HWND hTarg = CreateWindowW(L"BUTTON", GetKeyName(r->targetKey).c_str(), WS_CHILD | BS_OWNERDRAW, 156, row1, 78, 32, g_hwndMain, (HMENU)(UINT_PTR)(baseId+1), NULL, NULL);
        HWND hDel = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | BS_OWNERDRAW, 242, row1, 32, 32, g_hwndMain, (HMENU)(UINT_PTR)(baseId+4), NULL, NULL);

        HWND hLblHold = CreateWindowW(L"STATIC", L"Hold:", WS_CHILD | SS_CENTERIMAGE, 46, row2, 36, 32, g_hwndMain, NULL, NULL, NULL);
        HWND hEdHold = CreateWindowA("EDIT", FormatRangeA(r->holdMinMs.load(), r->holdMaxMs.load()).c_str(), WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 88, row2 + 7, 49, 18, g_hwndMain, (HMENU)(UINT_PTR)(baseId+2), NULL, NULL);
        SetWindowLongPtrA(hEdHold, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        HWND hLblInt = CreateWindowW(L"STATIC", L"Int:", WS_CHILD | SS_CENTERIMAGE, 167, row2, 28, 32, g_hwndMain, NULL, NULL, NULL);
        HWND hEdInt = CreateWindowA("EDIT", FormatRangeA(r->intervalMinMs.load(), r->intervalMaxMs.load()).c_str(), WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 201, row2 + 7, 49, 18, g_hwndMain, (HMENU)(UINT_PTR)(baseId+3), NULL, NULL);
        SetWindowLongPtrA(hEdInt, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

        SendMessage(hTrig, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hArrow, WM_SETFONT, (WPARAM)(hRuleArrowFont ? hRuleArrowFont : hFont), TRUE);
        SendMessage(hTarg, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hDel, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hLblHold, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hEdHold, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hLblInt, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hEdInt, WM_SETFONT, (WPARAM)hFont, TRUE);

        SetWindowLongPtrW(hTrig, GWLP_WNDPROC, (LONG_PTR)ButtonSubclassProc);
        SetWindowLongPtrW(hTarg, GWLP_WNDPROC, (LONG_PTR)ButtonSubclassProc);
        SetWindowLongPtrW(hDel, GWLP_WNDPROC, (LONG_PTR)ButtonSubclassProc);

        g_ruleUIControls.push_back(hTrig); g_ruleUIControls.push_back(hArrow); g_ruleUIControls.push_back(hTarg); g_ruleUIControls.push_back(hDel);
        g_ruleUIControls.push_back(hLblHold); g_ruleUIControls.push_back(hEdHold); g_ruleUIControls.push_back(hLblInt); g_ruleUIControls.push_back(hEdInt);

        i++;
    }

    // Page height: status row + preset card + rules card (+16 bottom margin).
    const int ruleCount = static_cast<int>(preset.rules.size());
    int neededHeight = UgUi::NextCardTop + 66 + 16;                 // header-only card
    if (ruleCount > 0) neededHeight += UgUi::Gap + ruleCount * 98 + (ruleCount - 1) * UgUi::Gap;

    SetWindowPos(g_hwndMain, NULL, 0, 0, HOST_W, neededHeight, SWP_NOMOVE | SWP_NOZORDER | SWP_NOREDRAW);
        if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_CONTENT_HEIGHT, 2, neededHeight);

    // Reveal the rebuilt controls together; their first paint is handled by
    // the single dirty-region redraw below rather than one-by-one during creation.
    for (HWND h : g_ruleUIControls) {
        if (h && IsWindow(h))
            SetWindowPos(h, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOREDRAW);
    }

    g_loadingUI = false;
    UpdateLabels();
    if (g_hwndMain) {
        SendMessageW(g_hwndMain, WM_SETREDRAW, TRUE, 0);
        RECT dirty{ 0, UgUi::NextCardTop - 8, std::max<LONG>(oldClient.right, HOST_W), std::max<LONG>(oldClient.bottom, static_cast<LONG>(neededHeight)) };
        RedrawWindow(g_hwndMain, &dirty, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN);
    }
}

void UpdateStatusDisplay() {
    if (g_hStatusLbl) {
        SetFontIfChanged(g_hStatusLbl, hBoldFont);
        if (SetTextIfChanged(g_hStatusLbl, g_engineActive.load() ? L"ON" : L"OFF")) {
            InvalidateRect(g_hStatusLbl, NULL, FALSE);
        }
    }
}

void UpdateLabels() {
    g_loadingUI = true;
    
    SetTextIfChanged(g_hLblShowHide, L"Show/Hide [" + GetKeyName(g_hkShowHide) + L"]");
    if (g_bindTarget != BindTarget::GlobalShowHide) {
        SetTextIfChanged(g_hBtnShowHide, L"Bind");
    }

    SetTextIfChanged(g_hLblEngine, L"Engine [" + GetKeyName(g_hkEngine) + L"]");
    if (g_hLblHint) SetTextIfChanged(g_hLblHint, L"Engine " + GetKeyName(g_hkEngine));
    if (g_bindTarget != BindTarget::GlobalEngine) {
        SetTextIfChanged(g_hBtnEngine, L"Bind");
    }

    UpdateStatusDisplay();
    
    if (!g_presets.empty() && g_currentPresetIdx >= 0 && g_currentPresetIdx < (int)g_presets.size()) {
        auto& rules = g_presets[g_currentPresetIdx].rules;
        for (size_t i = 0; i < rules.size(); ++i) {
            int baseId = CK_RULE_ID_BASE + (i * CK_RULE_ID_STEP);
            SetTextIfChanged(GetDlgItem(g_hwndMain, baseId), GetKeyName(rules[i]->triggerKey));
            SetTextIfChanged(GetDlgItem(g_hwndMain, baseId + 1), GetKeyName(rules[i]->targetKey));
        }
    }
    
    g_loadingUI = false;
    if (g_hostWindow && g_moduleWindows[1]) PostMessageW(g_moduleWindows[1], HOST_WM_REFRESH_SETTINGS, 0, 0);
}

void AddDefaultPreset() {
    Preset p;
    p.name = g_presets.empty() ? L"Default" : L"Preset " + std::to_wstring(g_presets.size() + 1);
    auto r = std::make_unique<Rule>();
    r->triggerKey = VK_RBUTTON;
    r->targetKey = VK_LBUTTON;
    r->holdMinMs = 20.0; r->holdMaxMs = 20.0;
    r->intervalMinMs = 30.0; r->intervalMaxMs = 30.0;
    p.rules.push_back(std::move(r));
    g_presets.push_back(std::move(p));
}

void SwitchPreset(int newIndex) {
    if (newIndex < 0 || newIndex >= (int)g_presets.size()) return;
    
    bool engineWasActive = g_engineActive.exchange(false);
    for (auto& r : g_presets[g_currentPresetIdx].rules) r->Stop();
    
    g_currentPresetIdx = newIndex;
    RebuildUI(); 

    for (auto& r : g_presets[g_currentPresetIdx].rules) r->Start();
    
    g_engineActive = engineWasActive;
    UpdateLabels();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_CREATE: {
            if (!g_hostWindow) ApplyStealth(hwnd); 

            hBgBrush = CreateSolidBrush(CLR_BG);
            hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
            hCardBrush = CreateSolidBrush(UG_CLR_CARD);
            hSubCardBrush = CreateSolidBrush(g_ugTheme.dark ? RGB(20, 20, 23) : RGB(244, 244, 248));

            hFont = CreateFontA(15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            hBoldFont = CreateFontA(15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            hSmallFont = CreateFontA(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            hRuleArrowFont = CreateFontA(32, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            g_hHotkeyFont = CreateFontW(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

            g_hStatusLbl = CreateWindowW(L"STATIC", L"OFF", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE, 26, 4, 60, 24, hwnd, NULL, NULL, NULL);
            g_hLblHint = CreateWindowW(L"STATIC", L"Engine", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE, 208, 4, 88, 24, hwnd, NULL, NULL, NULL);
            g_hBtnMinimize = CreateWindowW(L"BUTTON", L"-", WS_CHILD | BS_OWNERDRAW, 210, 16, 28, 28, hwnd, (HMENU)(UINT_PTR)CK_ID_BTN_MINIMIZE, NULL, NULL);
            g_hBtnClose = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | BS_OWNERDRAW, 238, 16, 28, 28, hwnd, (HMENU)(UINT_PTR)CK_ID_BTN_CLOSE, NULL, NULL);

            // Row 1: Presets
            g_hCombo = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 33, 89, 142, 180, hwnd, (HMENU)CK_ID_COMBO_PRESETS, NULL, NULL);
            SendMessageW(g_hCombo, CB_SETITEMHEIGHT, (WPARAM)-1, 26);
            SendMessageW(g_hCombo, CB_SETDROPPEDWIDTH, 190, 0);   // the list opens wider than the field, to the right
            g_OldComboProc = (WNDPROC)SetWindowLongPtrA(g_hCombo, GWLP_WNDPROC, (LONG_PTR)ComboSubclassProc);

            g_hBtnAddP = CreateWindowW(L"BUTTON", L"+", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 183, 89, 32, 32, hwnd, (HMENU)CK_ID_BTN_ADD_PRESET, NULL, NULL);
            g_hBtnDelP = CreateWindowW(L"BUTTON", L"-", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 219, 89, 32, 32, hwnd, (HMENU)CK_ID_BTN_DEL_PRESET, NULL, NULL);
            g_hBtnRenP = CreateWindowW(L"BUTTON", L"\x270E", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 255, 89, 32, 32, hwnd, (HMENU)CK_ID_BTN_REN_PRESET, NULL, NULL);

            g_hEditRen = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_CENTER | ES_AUTOHSCROLL, 36, 96, 136, 18, hwnd, (HMENU)CK_ID_EDIT_RENAME, NULL, NULL);
            SendMessageW(g_hEditRen, WM_SETFONT, (WPARAM)hFont, FALSE);
            g_OldEditProc = (WNDPROC)SetWindowLongPtrA(g_hEditRen, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

            g_hStaticDelPrompt = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_ENDELLIPSIS, 33, 89, 142, 32, hwnd, NULL, NULL, NULL);

            g_hBtnOkAction = CreateWindowW(L"BUTTON", L"\x2713", WS_CHILD | BS_OWNERDRAW, 183, 89, 48, 32, hwnd, (HMENU)CK_ID_BTN_OK_ACTION, NULL, NULL);
            g_hBtnCancelAction = CreateWindowW(L"BUTTON", L"\x2715", WS_CHILD | BS_OWNERDRAW, 239, 89, 48, 32, hwnd, (HMENU)CK_ID_BTN_CANCEL_ACTION, NULL, NULL);

            // Row 2: Show/Hide line
            g_hLblShowHide = CreateWindowW(L"STATIC", L"Show/Hide [None]", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 92, 160, 24, hwnd, NULL, NULL, NULL);
            g_hValShowHide = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE, 92, 92, 60, 24, hwnd, NULL, NULL, NULL);
            g_hBtnShowHide = CreateWindowW(L"BUTTON", L"Bind", WS_CHILD | BS_OWNERDRAW, 202, 92, 60, 24, hwnd, (HMENU)CK_ID_BTN_SHOWHIDE, NULL, NULL);

            // Row 3: Engine line
            g_hLblEngine = CreateWindowW(L"STATIC", L"Engine [F6]", WS_CHILD | SS_LEFT | SS_CENTERIMAGE, 20, 122, 160, 24, hwnd, NULL, NULL, NULL);
            if (g_hHotkeyFont) SendMessageW(g_hLblEngine, WM_SETFONT, reinterpret_cast<WPARAM>(g_hHotkeyFont), FALSE);
            g_hValEngine = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE, 92, 122, 60, 24, hwnd, NULL, NULL, NULL);
            g_hBtnEngine = CreateWindowW(L"BUTTON", L"Bind", WS_CHILD | BS_OWNERDRAW, 202, 122, 60, 24, hwnd, (HMENU)CK_ID_BTN_ENGINE, NULL, NULL);

            // Row 4: "Rules:" and "+" button
            g_hLblRule = CreateWindowW(L"STATIC", L"Rules:", WS_CHILD | SS_CENTERIMAGE, 26, 92, 45, 24, hwnd, NULL, NULL, NULL);
            g_hBtnAddRule = CreateWindowW(L"BUTTON", L"+ Add rule", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 187, 171, 100, 32, hwnd, (HMENU)CK_ID_BTN_ADD_RULE, NULL, NULL);

            g_OldButtonProc = (WNDPROC)GetWindowLongPtrW(g_hBtnClose, GWLP_WNDPROC);
            EnumChildWindows(hwnd, [](HWND child, LPARAM param) -> BOOL {
                char cls[32] = { 0 };
                GetClassNameA(child, cls, sizeof(cls));
                if (_stricmp(cls, "BUTTON") == 0) {
                    SetWindowLongPtrW(child, GWLP_WNDPROC, (LONG_PTR)ButtonSubclassProc);
                }
                SendMessage(child, WM_SETFONT, (WPARAM)param, TRUE);
                return TRUE;
            }, (LPARAM)hFont);
            if (g_hLblEngine && g_hHotkeyFont) SendMessageW(g_hLblEngine, WM_SETFONT, reinterpret_cast<WPARAM>(g_hHotkeyFont), TRUE);

            if (g_hLblHint && g_hHotkeyFont) SendMessageW(g_hLblHint, WM_SETFONT, reinterpret_cast<WPARAM>(g_hHotkeyFont), TRUE);
            UpdateStatusDisplay();
            break;
        }

        case WM_LBUTTONDOWN: {
            HostBeginDrag();
            return 0;
        }

        case WM_NCHITTEST: {
            LRESULT hit = DefWindowProcA(hwnd, msg, wParam, lParam);
            if (hit == HTLEFT || hit == HTRIGHT || hit == HTTOP || hit == HTBOTTOM ||
                hit == HTTOPLEFT || hit == HTTOPRIGHT || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) {
                return HTCLIENT;
            }
            return hit;
        }


        case WM_MEASUREITEM: {
            LPMEASUREITEMSTRUCT lpmis = (LPMEASUREITEMSTRUCT)lParam;
            if (lpmis->CtlID == CK_ID_COMBO_PRESETS) {
                lpmis->itemHeight = 22;
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT lpdis = (LPDRAWITEMSTRUCT)lParam;
            if (lpdis->CtlID == CK_ID_COMBO_PRESETS) {
                if (lpdis->itemID == (UINT)-1) return TRUE;
                if (lpdis->itemState & ODS_COMBOBOXEDIT) {
                    InvalidateRect(lpdis->hwndItem, NULL, FALSE);
                    return TRUE;
                }
                bool isSelected = (lpdis->itemState & ODS_SELECTED);
                bool isEdit = false;

                COLORREF bgColor = (isSelected && !isEdit) ? g_ugTheme.listSel : CLR_EDIT_BG;
                HBRUSH bgb = CreateSolidBrush(bgColor);
                FillRect(lpdis->hDC, &lpdis->rcItem, bgb);
                DeleteObject(bgb);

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
                DrawGdiplusButton(lpdis);
                return TRUE;
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC screenDC = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            HDC hdc = CreateCompatibleDC(screenDC);
            HBITMAP paintBmp = CreateCompatibleBitmap(screenDC, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
            HGDIOBJ oldPaintBmp = SelectObject(hdc, paintBmp);
            {
            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, GetRValue(CLR_BG), GetGValue(CLR_BG), GetBValue(CLR_BG)));
            g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);

            // Status pill and hotkey chip.
            UgDrawField(g, 16, 2, 80, 28, 14.0f);
            UgDrawField(g, 200, 2, 104, 28, 14.0f);

            // Preset card.
            UgDrawCard(g, UgUi::CardX, UgUi::PresetCardTop, UgUi::CardW, UgUi::CardHeight(1));
            UgDrawCaption(g, UgUi::InnerX, UgUi::PresetCardTop + 17, L"PRESET");
            UgDrawField(g, UgUi::InnerX, UgUi::PresetRowY, UgUi::PresetComboW, UgUi::RowH);

            // Rules card: header row + one outlined block per rule (no dividers).
            int ruleCount = 0;
            if (!g_presets.empty() && g_currentPresetIdx >= 0 && g_currentPresetIdx < (int)g_presets.size())
                ruleCount = (int)g_presets[g_currentPresetIdx].rules.size();
            int rulesH = 66;
            if (ruleCount > 0) rulesH += UgUi::Gap + ruleCount * 98 + (ruleCount - 1) * UgUi::Gap;
            UgDrawCard(g, UgUi::CardX, UgUi::NextCardTop, UgUi::CardW, rulesH);
            UgDrawCaption(g, UgUi::InnerX, UgUi::NextCardTop + 17 + 8, L"RULES");
            for (int r = 0; r < ruleCount; ++r) {
                const int top = UgUi::NextCardTop + 17 + UgUi::RowH + UgUi::Gap + r * 106;
                const int row2 = top + 13 + 40;
                UgDrawOutline(g, UgUi::InnerX, top, UgUi::InnerW, 98, 8.0f);
                UgDrawField(g, 84, row2, 77, 32);
                UgDrawField(g, 197, row2, 77, 32);
                UgDrawUnit(g, 84, row2, 77, L"ms");
                UgDrawUnit(g, 197, row2, 77, L"ms");
            }

            }
            BitBlt(screenDC, ps.rcPaint.left, ps.rcPaint.top,
                   ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                   hdc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            SelectObject(hdc, oldPaintBmp);
            DeleteObject(paintBmp);
            DeleteDC(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case UG_WM_THEME: {
            HBRUSH oldBg = hBgBrush, oldEdit = hEditBgBrush, oldCard = hCardBrush, oldSub = hSubCardBrush;
            hBgBrush = CreateSolidBrush(CLR_BG);
            hEditBgBrush = CreateSolidBrush(CLR_EDIT_BG);
            hCardBrush = CreateSolidBrush(UG_CLR_CARD);
            hSubCardBrush = CreateSolidBrush(g_ugTheme.dark ? RGB(20, 20, 23) : RGB(244, 244, 248));
            if (oldBg) DeleteObject(oldBg);
            if (oldEdit) DeleteObject(oldEdit);
            if (oldCard) DeleteObject(oldCard);
            if (oldSub) DeleteObject(oldSub);
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdcStatic = (HDC)wParam;
            HWND hwndStatic = (HWND)lParam;
            SetBkMode(hdcStatic, TRANSPARENT);
            if (hwndStatic == g_hStatusLbl) {
                SetTextColor(hdcStatic, g_engineActive ? g_ugTheme.ok : CLR_TEXT_MUTED);
                return (LRESULT)hEditBgBrush;
            }
            if (hwndStatic == g_hLblHint) {
                SetTextColor(hdcStatic, CLR_TEXT_MUTED);
                return (LRESULT)hEditBgBrush;
            }
            const bool inRule = std::find(g_ruleUIControls.begin(), g_ruleUIControls.end(), hwndStatic) != g_ruleUIControls.end();
            wchar_t staticText[8]{};
            GetWindowTextW(hwndStatic, staticText, (int)_countof(staticText));
            SetTextColor(hdcStatic, wcscmp(staticText, L"›") == 0 ? CLR_TEXT_MUTED : CLR_TEXT);
            return (LRESULT)(inRule && hSubCardBrush ? hSubCardBrush : hCardBrush);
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

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int wmEvent = HIWORD(wParam);

            if (id == CK_ID_COMBO_PRESETS) {
                if (wmEvent == CBN_DROPDOWN) {
                    g_ComboPresetOpen = true;
                    HWND cmb = (HWND)lParam;
                    COMBOBOXINFO cbi = { sizeof(COMBOBOXINFO) };
                    if (GetComboBoxInfo(cmb, &cbi) && cbi.hwndList) {
                        ApplyCaptureAffinity(cbi.hwndList);
                        SetWindowTheme(cbi.hwndList, L"DarkMode_Explorer", NULL);

                        HMODULE hDwm = LoadLibraryA("dwmapi.dll");
                        if (hDwm) {
                            typedef HRESULT (WINAPI *pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
                            pfnDwmSetWindowAttribute setAttr = (pfnDwmSetWindowAttribute)GetProcAddress(hDwm, "DwmSetWindowAttribute");
                            if (setAttr) {
                                DWORD preference = 2;
                                setAttr(cbi.hwndList, 33, &preference, sizeof(preference));
                            }
                            FreeLibrary(hDwm);
                        }

                        WNDPROC currentProc = (WNDPROC)GetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC);
                        if (currentProc != ListSubclassProc) {
                            SetWindowLongPtrW(cbi.hwndList, GWLP_USERDATA, (LONG_PTR)currentProc);
                            SetWindowLongPtrW(cbi.hwndList, GWLP_WNDPROC, (LONG_PTR)ListSubclassProc);
                        }
                    }
                    InvalidateRect(cmb, NULL, FALSE);
                    UpdateWindow(cmb);
                } else if (wmEvent == CBN_CLOSEUP) {
                    g_ComboPresetOpen = false;
                    InvalidateRect((HWND)lParam, NULL, FALSE);
                    UpdateWindow((HWND)lParam);
                } else if (wmEvent == CBN_SELCHANGE) {
                    if (g_loadingUI) return 0;
                    int idx = SendMessageW(g_hCombo, CB_GETCURSEL, 0, 0);
                    if (idx != CB_ERR && idx != g_currentPresetIdx) {
                        SwitchPreset(idx);
                        SaveConfig();
                    }
                }
            }
            else if (wmEvent == EN_KILLFOCUS) {
                if (g_loadingUI) return 0;
                if (id >= CK_RULE_ID_BASE) {
                    SyncUItoData();
                }
            }
            else if (wmEvent == BN_CLICKED) {
                switch (id) {
                    case CK_ID_BTN_CLOSE:
                    case CK_ID_BTN_MINIMIZE:
                        break;
                    case CK_ID_BTN_ADD_PRESET:
                        SetPresetMode(PresetMode::Create);
                        break;
                    case CK_ID_BTN_DEL_PRESET:
                        if (g_presets.size() > 1) {
                            SetPresetMode(PresetMode::Delete);
                        }
                        break;
                    case CK_ID_BTN_REN_PRESET:
                        SetPresetMode(PresetMode::Rename);
                        break;
                    case CK_ID_BTN_CANCEL_ACTION:
                        SetPresetMode(PresetMode::Normal);
                        break;
                    case CK_ID_BTN_OK_ACTION: {
                        if (g_presetMode == PresetMode::Delete) {
                            if (g_presets.size() > 1) {
                                bool engineWasActive = g_engineActive.exchange(false);
                                for (auto& r : g_presets[g_currentPresetIdx].rules) r->Stop();
                                
                                g_presets.erase(g_presets.begin() + g_currentPresetIdx);
                                g_currentPresetIdx = 0;
                                
                                RebuildUI();
                                for (auto& r : g_presets[g_currentPresetIdx].rules) r->Start();
                                g_engineActive = engineWasActive;
                                SaveConfig();
                                UpdateLabels();
                            }
                            SetPresetMode(PresetMode::Normal);
                        } else if (g_presetMode == PresetMode::Create || g_presetMode == PresetMode::Rename) {
                            wchar_t buf[128];
                            GetWindowTextW(g_hEditRen, buf, 128);
                            std::wstring newName = NormalizeClassPresetNameW(buf);
                            
                            if (!newName.empty()) {
                                bool unique = true;
                                for (size_t i = 0; i < g_presets.size(); ++i) {
                                    if ((g_presetMode == PresetMode::Create || i != (size_t)g_currentPresetIdx) && _wcsicmp(g_presets[i].name.c_str(), newName.c_str()) == 0) {
                                        unique = false; break;
                                    }
                                }
                                if (unique) {
                                    bool engineWasActive = g_engineActive.exchange(false);
                                    
                                    const bool creatingPreset = (g_presetMode == PresetMode::Create);
                                    if (creatingPreset) {
                                        for (auto& r : g_presets[g_currentPresetIdx].rules) r->Stop();

                                        Preset p; p.name = newName;
                                        auto r = std::make_unique<Rule>();
                                        r->triggerKey = VK_RBUTTON; r->targetKey = VK_LBUTTON;
                                        r->holdMinMs = 20.0; r->holdMaxMs = 20.0; r->intervalMinMs = 30.0; r->intervalMaxMs = 30.0;
                                        p.rules.push_back(std::move(r));
                                        g_presets.push_back(std::move(p));
                                        g_currentPresetIdx = (int)g_presets.size() - 1;
                                        RebuildUI();
                                        for (auto& r : g_presets[g_currentPresetIdx].rules) r->Start();
                                    } else {
                                        g_presets[g_currentPresetIdx].name = newName;
                                        SyncClickPresetCombo();
                                    }
                                    SaveConfig();
                                    g_engineActive = engineWasActive;
                                    UpdateLabels();
                                    SetPresetMode(PresetMode::Normal);
                                } else {
                                    MessageBoxW(hwnd, L"Name already exists!", L"Error", MB_OK | MB_ICONERROR);
                                }
                            } else {
                                SetPresetMode(PresetMode::Normal);
                            }
                        }
                        break;
                    }
                    case CK_ID_BTN_SHOWHIDE:
                        g_bindTarget = BindTarget::GlobalShowHide;
                        SetWindowTextW(g_hBtnShowHide, L"...");
                        break;
                    case CK_ID_BTN_ENGINE:
                        g_bindTarget = BindTarget::GlobalEngine;
                        SetWindowTextW(g_hBtnEngine, L"...");
                        break;
                    case CK_ID_BTN_ADD_RULE: {
                        auto r = std::make_unique<Rule>();
                        r->Start();
                        g_presets[g_currentPresetIdx].rules.push_back(std::move(r));
                        SaveConfig();
                        RebuildUI();
                        break;
                    }
                    default:
                        if (id >= CK_RULE_ID_BASE) {
                            int rIdx = (id - CK_RULE_ID_BASE) / CK_RULE_ID_STEP;
                            int type = (id - CK_RULE_ID_BASE) % CK_RULE_ID_STEP;
                            auto& rules = g_presets[g_currentPresetIdx].rules;
                            if (rIdx < (int)rules.size()) {
                                if (type == 0) { 
                                    g_bindTarget = BindTarget::RuleTrigger;
                                    g_bindRule = rules[rIdx].get();
                                    SetWindowTextW((HWND)lParam, L"...");
                                } else if (type == 1) { 
                                    g_bindTarget = BindTarget::RuleAction;
                                    g_bindRule = rules[rIdx].get();
                                    SetWindowTextW((HWND)lParam, L"...");
                                } else if (type == 4) { 
                                    rules[rIdx]->Stop();
                                    rules.erase(rules.begin() + rIdx);
                                    SaveConfig();
                                    RebuildUI();
                                }
                            }
                        }
                        break;
                }
            }
            break;
        }

        case CK_WM_USER_UPDATE_UI:
            UpdateLabels();
            break;
        case CK_WM_USER_TOGGLE_ENGINE:
            g_engineActive = !g_engineActive;
            UpdateStatusDisplay();
            break;
        case CK_WM_USER_TOGGLE_VIS:
            if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_TOGGLE_VISIBILITY, 0, 0);
            else if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            else { ShowWindow(hwnd, SW_SHOWNOACTIVATE); UpdateWindow(hwnd); }
            break;
        case CK_WM_USER_SAVE_CONFIG:
            SaveConfig();
            break;
            
        case WM_CLOSE:
            if (g_hostWindow) { ShowWindow(hwnd, SW_HIDE); return 0; }
            break;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        
        case WM_DESTROY:
            SyncUItoData();
            if (hBgBrush) DeleteObject(hBgBrush);
            if (hEditBgBrush) DeleteObject(hEditBgBrush);
            if (hCardBrush) DeleteObject(hCardBrush);
            if (hSubCardBrush) DeleteObject(hSubCardBrush);
            if (hFont) DeleteObject(hFont);
            if (hBoldFont) DeleteObject(hBoldFont);
            if (hSmallFont) DeleteObject(hSmallFont);
            if (hRuleArrowFont) DeleteObject(hRuleArrowFont);
            if (g_hHotkeyFont) { DeleteObject(g_hHotkeyFont); g_hHotkeyFont = NULL; }
            PostQuitMessage(0);
            break;
        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI ModuleMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    if (!g_hostWindow && !IsAdmin()) {
        wchar_t szPath[MAX_PATH];
        GetModuleFileNameW(NULL, szPath, MAX_PATH);
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.lpVerb = L"runas";
        sei.lpFile = szPath;
        sei.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&sei);
        return 0; 
    }

    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"AutoClickerMutex_Global");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    timeBeginPeriod(1);

    LoadConfig();
    
    if (!g_presets.empty() && g_currentPresetIdx < (int)g_presets.size()) {
        for (auto& r : g_presets[g_currentPresetIdx].rules) r->Start();
    }

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    WNDCLASSW wc = {0};
    wc.style = 0;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(CLR_BG);
    wc.lpszClassName = L"AutoClickerClass";
    RegisterClassW(&wc);

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int spawnX = (screenW / 4) - (280 / 2);
    int spawnY = (screenH / 4) - (350 / 2);
    if (spawnX < 10) spawnX = 10;
    if (spawnY < 10) spawnY = 10;

    g_hwndMain = CreateWindowExW(WND_EX_STYLE, wc.lpszClassName, L"",
        WND_STYLE, 0, HOST_BAR_H, HOST_W, 350,
        g_hostWindow, NULL, hInstance, NULL);
    g_moduleWindows[2] = g_hwndMain;

    if (!g_hostWindow) ApplyStealth(g_hwndMain);

    HMODULE hDwm = g_hostWindow ? NULL : LoadLibraryA("dwmapi.dll");
    if (hDwm) {
        typedef HRESULT (WINAPI *pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
        pfnDwmSetWindowAttribute setAttr = (pfnDwmSetWindowAttribute)GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (setAttr) {
            DWORD preference = 2;
            setAttr(g_hwndMain, 33, &preference, sizeof(preference));
        }
        FreeLibrary(hDwm);
    }

    RebuildUI();
    ShowWindow(g_hwndMain, (!g_hostWindow || g_activeModule.load()==2) ? nCmdShow : SW_HIDE);
    RedrawWindow(g_hwndMain, nullptr, nullptr,
        RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    if (g_hostWindow) PostMessageW(g_hostWindow, HOST_WM_PAGE_READY, 2, 0);

    g_hKeyHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, hInstance, 0);
    g_hMouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, hInstance, 0);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnhookWindowsHookEx(g_hKeyHook);
    UnhookWindowsHookEx(g_hMouseHook);
    
    for (auto& p : g_presets) {
        for (auto& r : p.rules) r->Stop();
    }
    
    Gdiplus::GdiplusShutdown(gdiplusToken);
    timeEndPeriod(1);
    CloseHandle(hMutex);

    return (int)msg.wParam;
}
} // namespace ClickerModule
