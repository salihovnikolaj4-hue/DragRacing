#pragma once
#include "Common.h"

namespace NeedleEngine {
    constexpr int ROI_W = 270;
    constexpr int ROI_H = 270;

    struct Pixel {
        unsigned char b, g, r, a;
    };

    extern HWND g_main;
    extern double g_pressDurationMs;

    bool CopyPreviewData(std::vector<Pixel>& frame, int& cx, int& cy, int& radius,
                         std::array<double, 23>& ticks, bool& geometryReady,
                         bool& ticksReady, double& needleAngle, bool& haveNeedle);
    void GetDiagnostics(double& rpm, int& analysisFps, bool& calibrated, bool& tracking);
    bool GetCalibration(int& cx, int& cy, int& radius, double& zeroAngle,
                        double& sweepSpan, int& sweepDir,
                        std::array<double, 23>& tickAngles);
    bool RestoreCalibration(int cx, int cy, int radius, double zeroAngle,
                            double sweepSpan, int sweepDir,
                            const std::array<double, 23>& tickAngles);
    bool IsStartActive();
    int CurrentShiftStage();
    void SetStartIndicator(int x, int y, int w, int h, const std::vector<COLORREF>& tpl);
    bool HasStartIndicator();
    void InvalidateCalibration();
    void ResetROI();
    void ConfigureROI(int x, int y);
    void SetStartDelay(double value);
    void SetGearCount(int value);
    void SetThresholds(const std::array<double, 10>& values);
    void SetPressDuration(double value);
    void SetShiftKey(int vk);
    void StartWorker();
    void StopWorker();
    bool StartShifting();
    void StopShifting();
    bool IsTracking();
    std::wstring GetStatus();
    bool HasROI();
    bool IsCalibrated();
}
