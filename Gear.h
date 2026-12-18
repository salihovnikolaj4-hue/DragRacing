#pragma once
#include "Common.h"

namespace GearModule {
    std::filesystem::path GetGearConfigDir();
    int WINAPI ModuleMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show);
}
