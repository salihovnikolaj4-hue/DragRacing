#pragma once
#include "Common.h"

namespace WarmUpModule {
namespace app {
    constexpr UINT BTN_RECORD  = 1008;
    constexpr UINT BTN_HK_PLAY = 1006;
    constexpr ULONG_PTR kGearInputTag = 0x47454152;

    enum class ListenTarget { None, Playback, Record };

    extern HWND g_main;
    extern UINT g_playHotkey;
    extern UINT g_recordHotkey;
    extern std::atomic<ListenTarget> g_listenTarget;
    extern std::atomic<ListenTarget> g_pendingHotkeyTarget;
    extern std::recursive_mutex g_hotkeyMutex;

    std::string WideToUtf8(const std::wstring& s);
    std::wstring FormatHotkey(UINT hk);
    int WINAPI AppMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow);
}
}
