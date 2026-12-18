#pragma once
#include "Common.h"

namespace ClickerModule {
    constexpr int CK_ID_BTN_SHOWHIDE = 106;
    constexpr int CK_ID_BTN_ENGINE   = 107;

    enum class BindTarget { None, GlobalShowHide, GlobalEngine, RuleTrigger, RuleAction };

    extern HWND g_hwndMain;
    extern UINT g_hkShowHide;
    extern std::atomic<UINT> g_hkEngineShared;
    extern BindTarget g_bindTarget;

    std::wstring GetKeyName(UINT vk);
    int WINAPI ModuleMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow);
}
