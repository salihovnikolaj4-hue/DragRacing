#include "Needle.h"
#include <dxgi1_2.h>
#include <d3d11.h>


namespace NeedleEngine {
// Needle Detector V15 Pro: Proven V12/V15 dial & needle detection + 240+ FPS fast capture + non-blocking shift pulse.

static constexpr UINT WM_APP_REFRESH = WM_APP + 10;
static constexpr double PI = 3.14159265358979323846;

HWND g_main = nullptr;
static std::vector<Pixel> g_frame(ROI_W * ROI_H);
static std::mutex g_dataMutex;
static std::mutex g_statusMutex;
static std::atomic<bool> g_workerStop{false};
static std::thread g_worker;
static std::atomic<bool> g_workerRunning{false};
static RECT g_roi{0, 0, ROI_W, ROI_H};
static bool g_haveROI = false;
static bool g_tracking = false, g_haveZero = false, g_rpmReady = false;
static int g_analysisFps = 0;
static double g_zeroAngle = 0.0, g_sweepSpan = 0.0, g_rpm = 0.0;
static int g_sweepDir = 1;
static double g_angle = 0.0;
static int g_cx = ROI_W / 2, g_cy = ROI_H / 2, g_radius = 108;
static bool g_geometryReady = false;
static std::array<double, 23> g_tickAngles{};
struct TickMask { POINT start{}; POINT end{}; bool valid = false; };
static std::array<TickMask, 22> g_tickMasks{};
static std::array<double, 360> g_tickScores{};
static bool g_ticksReady = false;
static int g_shiftStage = 0;
static bool g_stageArmed = false;
static int g_thresholdCrossStreak = 0;
static std::atomic<ULONGLONG> g_startDetectedAtMs{0};
static std::atomic<int> g_shiftKeyVk{'D'};
static ULONGLONG g_cycleCompleteAt = 0;
static std::atomic<bool> g_waitForStartClear{false};
static double g_startDelayMs = 0.0;
static int g_activeGearCount = 5;
static std::array<double, 10> g_thresholds{{6500, 7000, 7500, 8000, 8500, 9000, 9500, 10000, 10500, 11000}};
double g_pressDurationMs = 15.0;
static RECT g_startRoi{0, 0, 0, 0};
static std::vector<COLORREF> g_startTemplate;
static std::atomic<bool> g_startConfigured{false};
static std::atomic<bool> g_startIndicatorActive{false};
static std::atomic<bool> g_startWasDetected{false};
static std::wstring g_statusText = L"Select tachometer area with needle resting at 0 RPM.";

// Non-blocking key release state so AnalysisWorker never stalls on Sleep()
static std::atomic<ULONGLONG> g_pendingKeyUpAtMs{0};
static std::atomic<int> g_pendingKeyUpVk{0};

static void Status(const wchar_t* s) {
    { std::lock_guard<std::mutex> lock(g_statusMutex); g_statusText = s; }
    if (g_main) PostMessageW(g_main, WM_APP_REFRESH, 0, 0);
}

static BITMAPINFO MakeBMI(int w, int h) {
    BITMAPINFO b{};
    b.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    b.bmiHeader.biWidth = w;
    b.bmiHeader.biHeight = -h;
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    b.bmiHeader.biCompression = BI_RGB;
    return b;
}

// Persistent GDI capture for Start Indicator template matching
struct StartAreaCapture {
    HDC screen = nullptr;
    HDC memory = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    void* bits = nullptr;
    int capW = 0;
    int capH = 0;

    bool Ensure(int w, int h) {
        if (w <= 0 || h <= 0) return false;
        if (memory && dib && bits && capW == w && capH == h) return true;
        Close();
        screen = GetDC(nullptr);
        if (!screen) return false;
        memory = CreateCompatibleDC(screen);
        if (!memory) { Close(); return false; }
        BITMAPINFO bmi = MakeBMI(w, h);
        dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dib || !bits) { Close(); return false; }
        oldBitmap = SelectObject(memory, dib);
        capW = w;
        capH = h;
        return true;
    }

    bool Match(int sx, int sy, int w, int h, const std::vector<COLORREF>& tpl) {
        if (w <= 0 || h <= 0 || tpl.size() != (size_t)w * (size_t)h) return false;
        if (!Ensure(w, h)) return false;
        if (!BitBlt(memory, 0, 0, w, h, screen, sx, sy, SRCCOPY)) return false;

        const Pixel* current = reinterpret_cast<const Pixel*>(bits);
        const int stepX = (std::max)(1, (w + 23) / 24);
        const int stepY = (std::max)(1, (h + 23) / 24);
        long long sumDr = 0, sumDg = 0, sumDb = 0;
        int count = 0;
        for (int y = 0; y < h; y += stepY) {
            for (int x = 0; x < w; x += stepX) {
                const size_t i = (size_t)y * w + x;
                const COLORREF t = tpl[i];
                const Pixel& c = current[i];
                sumDr += (int)c.r - (int)GetRValue(t);
                sumDg += (int)c.g - (int)GetGValue(t);
                sumDb += (int)c.b - (int)GetBValue(t);
                ++count;
            }
        }
        if (!count) return false;
        const int driftR = (int)(sumDr / count), driftG = (int)(sumDg / count), driftB = (int)(sumDb / count);
        int close = 0;
        long long error = 0;
        for (int y = 0; y < h; y += stepY) {
            for (int x = 0; x < w; x += stepX) {
                const size_t i = (size_t)y * w + x;
                const COLORREF t = tpl[i];
                const Pixel& c = current[i];
                const int dr = std::abs(((int)c.r - driftR) - (int)GetRValue(t));
                const int dg = std::abs(((int)c.g - driftG) - (int)GetGValue(t));
                const int db = std::abs(((int)c.b - driftB) - (int)GetBValue(t));
                error += dr + dg + db;
                if (dr <= 58 && dg <= 58 && db <= 58) ++close;
            }
        }
        const double ratio = (double)close / count;
        const double meanError = (double)error / (3.0 * count);
        return ratio >= 0.55 || meanError <= 34.0;
    }

    void Close() {
        if (memory && oldBitmap) SelectObject(memory, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memory) DeleteDC(memory);
        if (screen) ReleaseDC(nullptr, screen);
        screen = nullptr; memory = nullptr; dib = nullptr; oldBitmap = nullptr; bits = nullptr;
        capW = 0; capH = 0;
    }

    ~StartAreaCapture() { Close(); }
};

// High-speed capture: DXGI Desktop Duplication (GPU VRAM) with automatic GDI fallback.
enum class CaptureResult { NewFrame, UnchangedFrame, Failed };

struct FastCapture {
    ID3D11Device* d3dDevice = nullptr;
    ID3D11DeviceContext* d3dContext = nullptr;
    IDXGIOutputDuplication* dxgiDup = nullptr;
    ID3D11Texture2D* stagingTex = nullptr;
    int desktopW = 0;
    int desktopH = 0;
    bool useDxgi = false;
    bool hasValidFrame = false;
    int lastX = -99999;
    int lastY = -99999;
    ULONGLONG nextDxgiRetryMs = 0;

    HDC screen = nullptr, memory = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    void* bits = nullptr;

    bool InitDxgi() {
        CloseDxgi();
        IDXGIFactory1* factory = nullptr;
        if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory)) || !factory)
            return false;

        // Iterate hardware adapters and outputs to find an active output supporting DuplicateOutput
        // (especially important on multi-GPU / hybrid setups).
        for (UINT ai = 0; ; ++ai) {
            IDXGIAdapter1* adapter = nullptr;
            if (factory->EnumAdapters1(ai, &adapter) == DXGI_ERROR_NOT_FOUND)
                break;

            DXGI_ADAPTER_DESC1 adesc{};
            adapter->GetDesc1(&adesc);
            if (adesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                adapter->Release();
                continue;
            }

            D3D_FEATURE_LEVEL fl;
            ID3D11Device* dev = nullptr;
            ID3D11DeviceContext* ctx = nullptr;
            HRESULT hr = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                &dev, &fl, &ctx);
            if (SUCCEEDED(hr) && dev && ctx) {
                for (UINT oi = 0; ; ++oi) {
                    IDXGIOutput* output = nullptr;
                    if (adapter->EnumOutputs(oi, &output) == DXGI_ERROR_NOT_FOUND)
                        break;

                    DXGI_OUTPUT_DESC outDesc{};
                    output->GetDesc(&outDesc);
                    if (!outDesc.AttachedToDesktop) {
                        output->Release();
                        continue;
                    }

                    IDXGIOutput1* output1 = nullptr;
                    hr = output->QueryInterface(__uuidof(IDXGIOutput1), (void**)&output1);
                    output->Release();
                    if (SUCCEEDED(hr) && output1) {
                        IDXGIOutputDuplication* dup = nullptr;
                        hr = output1->DuplicateOutput(dev, &dup);
                        output1->Release();
                        if (SUCCEEDED(hr) && dup) {
                            d3dDevice = dev;
                            d3dContext = ctx;
                            dxgiDup = dup;
                            desktopW = outDesc.DesktopCoordinates.right - outDesc.DesktopCoordinates.left;
                            desktopH = outDesc.DesktopCoordinates.bottom - outDesc.DesktopCoordinates.top;
                            adapter->Release();
                            factory->Release();
                            goto dxgi_created_ok;
                        }
                    }
                }
                ctx->Release();
                dev->Release();
            }
            adapter->Release();
        }
        factory->Release();
        return false;

    dxgi_created_ok:

        D3D11_TEXTURE2D_DESC td{};
        td.Width = ROI_W;
        td.Height = ROI_H;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        HRESULT hr = d3dDevice->CreateTexture2D(&td, nullptr, &stagingTex);
        if (FAILED(hr) || !stagingTex) { CloseDxgi(); return false; }

        useDxgi = true;
        hasValidFrame = false;
        return true;
    }

    void CloseDxgi() {
        useDxgi = false;
        hasValidFrame = false;
        if (stagingTex) { stagingTex->Release(); stagingTex = nullptr; }
        if (dxgiDup) { dxgiDup->Release(); dxgiDup = nullptr; }
        if (d3dContext) { d3dContext->Release(); d3dContext = nullptr; }
        if (d3dDevice) { d3dDevice->Release(); d3dDevice = nullptr; }
    }

    bool InitGdi() {
        if (memory && bits) return true;
        screen = GetDC(nullptr); if (!screen) return false;
        memory = CreateCompatibleDC(screen); if (!memory) return false;
        BITMAPINFO bmi = MakeBMI(ROI_W, ROI_H);
        dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dib || !bits) return false;
        oldBitmap = SelectObject(memory, dib);
        return true;
    }

    bool Init() {
        InitDxgi();
        return InitGdi();
    }

    CaptureResult Capture(std::vector<Pixel>& out, int x, int y, bool forceFresh) {
        if (x != lastX || y != lastY) {
            lastX = x;
            lastY = y;
            hasValidFrame = false;
        }

        // During initial dial calibration, always capture a guaranteed fresh frame via GDI
        // so we never calibrate on an empty DXGI desktop buffer before a screen flip.
        if (!forceFresh && useDxgi && dxgiDup && stagingTex && x >= 0 && y >= 0 &&
            x + ROI_W <= desktopW && y + ROI_H <= desktopH) {
            IDXGIResource* desktopRes = nullptr;
            DXGI_OUTDUPL_FRAME_INFO frameInfo{};
            HRESULT hr = dxgiDup->AcquireNextFrame(0, &frameInfo, &desktopRes);
            if (SUCCEEDED(hr) && desktopRes) {
                ID3D11Texture2D* desktopTex = nullptr;
                hr = desktopRes->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&desktopTex);
                desktopRes->Release();
                if (SUCCEEDED(hr) && desktopTex) {
                    D3D11_BOX box{};
                    box.left = (UINT)x;
                    box.top = (UINT)y;
                    box.front = 0;
                    box.right = (UINT)(x + ROI_W);
                    box.bottom = (UINT)(y + ROI_H);
                    box.back = 1;
                    d3dContext->CopySubresourceRegion(stagingTex, 0, 0, 0, 0, desktopTex, 0, &box);
                    desktopTex->Release();
                    dxgiDup->ReleaseFrame();

                    D3D11_MAPPED_SUBRESOURCE mapped{};
                    if (SUCCEEDED(d3dContext->Map(stagingTex, 0, D3D11_MAP_READ, 0, &mapped))) {
                        out.resize((size_t)ROI_W * ROI_H);
                        const unsigned char* src = reinterpret_cast<const unsigned char*>(mapped.pData);
                        Pixel* dst = out.data();
                        for (int row = 0; row < ROI_H; ++row) {
                            std::memcpy(dst + (size_t)row * ROI_W,
                                        src + (size_t)row * mapped.RowPitch,
                                        (size_t)ROI_W * sizeof(Pixel));
                        }
                        d3dContext->Unmap(stagingTex, 0);
                        hasValidFrame = true;
                        return CaptureResult::NewFrame;
                    }
                } else {
                    dxgiDup->ReleaseFrame();
                }
            } else if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
                if (hasValidFrame && out.size() == (size_t)ROI_W * ROI_H)
                    return CaptureResult::UnchangedFrame;
                // No valid frame captured yet at this ROI — fall through to GDI for the first frame!
            } else if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL) {
                CloseDxgi();
                nextDxgiRetryMs = GetTickCount64() + 1500;
            }
        } else if (!useDxgi && GetTickCount64() >= nextDxgiRetryMs) {
            nextDxgiRetryMs = GetTickCount64() + 3000;
            InitDxgi();
        }

        if (!memory || !bits) return CaptureResult::Failed;
        if (!BitBlt(memory, 0, 0, ROI_W, ROI_H, screen, x, y, SRCCOPY)) return CaptureResult::Failed;
        out.resize((size_t)ROI_W * ROI_H);
        std::memcpy(out.data(), bits, (size_t)ROI_W * ROI_H * sizeof(Pixel));
        hasValidFrame = true;
        return CaptureResult::NewFrame;
    }

    void Close() {
        CloseDxgi();
        if (memory && oldBitmap) SelectObject(memory, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memory) DeleteDC(memory);
        if (screen) ReleaseDC(nullptr, screen);
        screen = nullptr; memory = nullptr; dib = nullptr; oldBitmap = nullptr; bits = nullptr;
    }
    ~FastCapture() { Close(); }
};

static double WrapPositive(double a) { while (a < 0) a += 360; while (a >= 360) a -= 360; return a; }

static bool FindDialGeometry() {
    auto lum = [&](int x, int y) -> double {
        if (x < 1 || x >= ROI_W - 1 || y < 1 || y >= ROI_H - 1) return 0;
        const Pixel& p = g_frame[(size_t)y * ROI_W + x];
        return 0.114 * p.b + 0.587 * p.g + 0.299 * p.r;
    };
    double best = -1;
    int bx = ROI_W / 2, by = ROI_H / 2, br = 108;
    // Exact V15 search range shifted +10px for 270x270 center (135, 135), keeping radius 94..123
    // The 72 sampling directions depend only on k: precompute them once with the very same
    // expressions the loop used, so scores stay bit-identical while ~870k trig re-evaluations vanish.
    double dirCos[72], dirSin[72];
    int offX[72], offY[72];
    for (int k = 0; k < 72; k++) {
        const double a = (2.0 * PI * k) / 72.0;
        dirCos[k] = cos(a);
        dirSin[k] = sin(a);
        offX[k] = (int)std::lround(2 * cos(a));
        offY[k] = (int)std::lround(2 * sin(a));
    }
    for (int cy = 106; cy <= 166; cy += 2) {
        for (int cx = 110; cx <= 160; cx += 2) {
            for (int radius = 94; radius <= 123; radius += 2) {
                double score = 0;
                for (int k = 0; k < 72; k++) {
                    int x = (int)std::lround(cx + radius * dirCos[k]);
                    int y = (int)std::lround(cy + radius * dirSin[k]);
                    score += std::abs(lum(x + offX[k], y + offY[k]) - lum(x - offX[k], y - offY[k]));
                }
                if (score > best) { best = score; bx = cx; by = cy; br = radius; }
            }
        }
    }
    if (best < 500) return false;
    g_cx = bx; g_cy = by; g_radius = br; g_geometryReady = true;
    return true;
}

static double FrameLuma(int x, int y) {
    if (x < 1 || x >= ROI_W - 1 || y < 1 || y >= ROI_H - 1) return 0;
    const Pixel& p = g_frame[(size_t)y * ROI_W + x];
    return 0.114 * p.b + 0.587 * p.g + 0.299 * p.r;
}

// Proven V12/V15 dial major ticks detector
static bool DetectMajorTicks() {
    g_tickAngles.fill(0.0);
    if (!g_geometryReady || !g_haveZero) return false;

    for (int d = 0; d < 360; d++) {
        const double a = d * PI / 180.0, ux = std::cos(a), uy = std::sin(a);
        double total = 0; int n = 0;
        for (double r = g_radius * 0.70; r <= g_radius * 0.91; r += 1.5) {
            int x = (int)std::lround(g_cx + ux * r), y = (int)std::lround(g_cy + uy * r);
            double c = FrameLuma(x, y);
            double side1 = FrameLuma((int)std::lround(x - uy * 3), (int)std::lround(y + ux * 3));
            double side2 = FrameLuma((int)std::lround(x + uy * 3), (int)std::lround(y - ux * 3));
            total += std::max(0.0, c - (side1 + side2) * 0.5);
            ++n;
        }
        g_tickScores[d] = n ? total / n : 0.0;
    }

    struct Peak { double angle; double score; };
    std::vector<Peak> peaks;
    for (int d = 0; d < 360; ++d) {
        double v = g_tickScores[d];
        if (v < 3.0) continue;
        const double left = g_tickScores[(d + 359) % 360];
        const double right = g_tickScores[(d + 1) % 360];
        if (v >= left && v >= right) {
            const double denom = left - 2.0 * v + right;
            double sub = 0.0;
            if (std::abs(denom) > 1e-6)
                sub = std::clamp(0.5 * (left - right) / denom, -0.5, 0.5);
            peaks.push_back({WrapPositive((double)d + sub), v});
        }
    }
    if (peaks.size() < 18) return false;

    double bestScore = -1e30, bestSpan = 0.0;
    int bestDir = 1;
    std::array<double, 23> bestAngles{};

    // Hoisted out of the span loop: every pass fully rewrites the dp/take cells it
    // reads (i = 1..22, j = 1..n; dp[i][0] stays NEG, dp[0][j] is reset each pass),
    // so reusing the buffers is bit-identical to per-span allocation.
    const double NEG = -1e30;
    const int maxN = (int)peaks.size();
    std::vector<std::vector<double>> dp(23, std::vector<double>(maxN + 1, NEG));
    std::vector<std::vector<short>> take(23, std::vector<short>(maxN + 1, 0));
    std::vector<Peak> ordered;
    ordered.reserve(peaks.size());

    for (int dir : {-1, 1}) {
        for (double span = 220.0; span <= 310.0; span += 0.5) {
            ordered.clear();
            for (const auto& p : peaks) {
                double pos = WrapPositive(dir * (p.angle - g_zeroAngle));
                if (pos > 1.0 && pos < span + 7.0) ordered.push_back({pos, p.score});
            }
            std::sort(ordered.begin(), ordered.end(),
                [](const Peak& a, const Peak& b) { return a.angle < b.angle; });
            const int n = (int)ordered.size();
            if (n < 22) continue;

            for (int j = 0; j <= n; j++) dp[0][j] = 0.0;
            for (int i = 1; i <= 22; i++) {
                const double expected = span * i / 22.0;
                for (int j = 1; j <= n; j++) {
                    dp[i][j] = dp[i][j - 1];
                    take[i][j] = 0;
                    double pos = ordered[j - 1].angle;
                    double delta = std::abs(pos - expected);
                    if (delta <= 7.0 && dp[i - 1][j - 1] > NEG / 2) {
                        double strength = std::log1p(std::max(0.0, ordered[j - 1].score));
                        double value = dp[i - 1][j - 1] + strength - 0.10 * delta * delta;
                        if (value > dp[i][j]) { dp[i][j] = value; take[i][j] = 1; }
                    }
                }
            }
            if (dp[22][n] > bestScore) {
                std::array<double, 23> candidate{};
                int j = n;
                bool ok = true;
                for (int i = 22; i >= 1; i--) {
                    while (j > 0 && !take[i][j]) --j;
                    if (j <= 0) { ok = false; break; }
                    candidate[i] = WrapPositive(g_zeroAngle + dir * ordered[j - 1].angle);
                    --j;
                }
                if (ok) {
                    bestScore = dp[22][n];
                    bestSpan = span;
                    bestDir = dir;
                    candidate[0] = g_zeroAngle;
                    bestAngles = candidate;
                }
            }
        }
    }
    if (bestSpan <= 0.0 || bestScore < 10.0) return false;
    g_sweepSpan = bestSpan;
    g_sweepDir = bestDir;
    g_tickAngles = bestAngles;

    for (auto& mask : g_tickMasks) mask.valid = false;
    for (int i = 1; i <= 22; i++) {
        const double a = g_tickAngles[i] * PI / 180.0;
        const double ux = std::cos(a), uy = std::sin(a);
        const int r0 = (int)std::lround(g_radius * 0.70);
        const int r1 = (int)std::lround(g_radius * 0.91);
        const int tangentialRadius = 8;
        const int nr = r1 - r0 + 1, nt = 2 * tangentialRadius + 1;
        std::vector<unsigned char> binary((size_t)nr * nt, 0), seen((size_t)nr * nt, 0);
        auto idx = [&](int rr, int tt) { return (size_t)rr * nt + (tt + tangentialRadius); };
        for (int rr = 0; rr < nr; rr++) for (int tt = -tangentialRadius; tt <= tangentialRadius; tt++) {
            const double rad = r0 + rr;
            const int x = (int)std::lround(g_cx + ux * rad - uy * tt);
            const int y = (int)std::lround(g_cy + uy * rad + ux * tt);
            const double c = FrameLuma(x, y);
            const double s1 = FrameLuma((int)std::lround(x + uy * 3), (int)std::lround(y - ux * 3));
            const double s2 = FrameLuma((int)std::lround(x - uy * 3), (int)std::lround(y + ux * 3));
            if (c >= 48.0 && c - (s1 + s2) * 0.5 >= 7.0) binary[idx(rr, tt)] = 1;
        }
        struct Component { std::vector<POINT> pixels; int rmin = 9999, rmax = -1, tmin = 9999, tmax = -9999; };
        std::vector<Component> candidates;
        for (int rr = 0; rr < nr; rr++) for (int tt = -tangentialRadius; tt <= tangentialRadius; tt++) {
            size_t seed = idx(rr, tt);
            if (!binary[seed] || seen[seed]) continue;
            Component comp;
            std::vector<std::pair<int, int>> stack{{rr, tt}}; seen[seed] = 1;
            while (!stack.empty()) {
                auto [cr, ct] = stack.back(); stack.pop_back();
                const double rad = r0 + cr;
                int x = (int)std::lround(g_cx + ux * rad - uy * ct);
                int y = (int)std::lround(g_cy + uy * rad + ux * ct);
                comp.pixels.push_back(POINT{(LONG)x, (LONG)y});
                comp.rmin = std::min(comp.rmin, cr); comp.rmax = std::max(comp.rmax, cr);
                comp.tmin = std::min(comp.tmin, ct); comp.tmax = std::max(comp.tmax, ct);
                for (int dr = -1; dr <= 1; dr++) for (int dt = -1; dt <= 1; dt++) {
                    if (!dr && !dt) continue;
                    int rr2 = cr + dr, tt2 = ct + dt;
                    if (rr2 < 0 || rr2 >= nr || tt2 < -tangentialRadius || tt2 > tangentialRadius) continue;
                    size_t j = idx(rr2, tt2);
                    if (binary[j] && !seen[j]) { seen[j] = 1; stack.push_back({rr2, tt2}); }
                }
            }
            int radialLen = comp.rmax - comp.rmin + 1;
            int tangentialWidth = comp.tmax - comp.tmin + 1;
            int area = (int)comp.pixels.size();
            if (radialLen >= 4 && radialLen <= 15 && tangentialWidth <= 5 &&
                area >= 5 && area <= 48 && radialLen >= tangentialWidth + 2)
                candidates.push_back(std::move(comp));
        }
        if (candidates.empty()) {
            for (auto& m : g_tickMasks) m.valid = false;
            return false;
        }
        const double targetR = g_radius * 0.825;
        auto quality = [&](const Component& c) {
            double center = (r0 + (c.rmin + c.rmax) * 0.5);
            double radialLen = c.rmax - c.rmin + 1;
            return (double)c.pixels.size() * 1.5 + radialLen * 2.0 -
                   std::abs(center - targetR) * 2.5 - (c.tmax - c.tmin + 1) * 1.5;
        };
        auto bestIt = std::max_element(candidates.begin(), candidates.end(),
            [&](const Component& x, const Component& y) { return quality(x) < quality(y); });
        double meanT = 0.0;
        for (const POINT& q : bestIt->pixels) {
            const double dx = q.x - g_cx, dy = q.y - g_cy;
            meanT += -dx * uy + dy * ux;
        }
        meanT /= std::max<size_t>(1, bestIt->pixels.size());
        const double ra = r0 + bestIt->rmin;
        const double rb = r0 + bestIt->rmax;
        TickMask& mask = g_tickMasks[(size_t)i - 1];
        mask.start = POINT{(LONG)std::lround(g_cx + ux * ra - uy * meanT),
                           (LONG)std::lround(g_cy + uy * ra + ux * meanT)};
        mask.end = POINT{(LONG)std::lround(g_cx + ux * rb - uy * meanT),
                         (LONG)std::lround(g_cy + uy * rb + ux * meanT)};
        mask.valid = true;
    }
    return true;
}

static bool g_haveLastNeedleAngle = false;
static double g_lastNeedleAngle = 0.0;

// Proven V15 needle detector
static bool DetectNeedle(double& outAngle) {
    if (g_frame.size() != (size_t)ROI_W * ROI_H) return false;
    const int cx = g_cx, cy = g_cy;
    struct BladeMeasure { double score = 0, offset = 0, radius = 0, weight = 0; };

    auto measure = [&](double deg) -> BladeMeasure {
        const double a = deg * PI / 180.0, ux = std::cos(a), uy = std::sin(a);
        BladeMeasure m; int count = 0;
        double offsetSum = 0.0, radiusSum = 0.0, weightSum = 0.0;
        for (int r = 28; r <= std::min(112, g_radius - 4); r += 2) {
            double profile[17]{};
            double peak = 0.0; int peakAt = 0;
            for (int off = -8; off <= 8; off++) {
                const int xx = (int)std::lround(cx + ux * r - uy * off);
                const int yy = (int)std::lround(cy + uy * r + ux * off);
                if (xx < 1 || xx >= ROI_W - 1 || yy < 1 || yy >= ROI_H - 1) continue;
                const Pixel& px = g_frame[(size_t)yy * ROI_W + xx];
                const double red = std::max(0.0, (double)px.r -
                    std::max((double)px.g, (double)px.b) * 1.06 - 5.0);
                const double lum = 0.114 * px.b + 0.587 * px.g + 0.299 * px.r;
                profile[off + 8] = red + 0.10 * std::max(0.0, lum - 65.0);
                if (profile[off + 8] > peak) { peak = profile[off + 8]; peakAt = off + 8; }
            }
            if (peak < 9.0) continue;
            const double edgeThreshold = std::max(7.0, peak * 0.32);
            int left = peakAt, right = peakAt;
            while (left > 0 && profile[left - 1] >= edgeThreshold) --left;
            while (right < 16 && profile[right + 1] >= edgeThreshold) ++right;
            const double midOffset = ((left + right) * 0.5) - 8.0;
            const double w = peak;
            offsetSum += midOffset * w;
            radiusSum += r * w;
            weightSum += w;
            m.score += peak;
            ++count;
        }
        if (count) m.score /= count;
        if (weightSum > 1.0) {
            m.offset = offsetSum / weightSum;
            m.radius = radiusSum / weightSum;
            m.weight = weightSum;
        }
        return m;
    };

    auto objective = [&](double deg, BladeMeasure* out = nullptr) -> double {
        BladeMeasure m = measure(deg);
        if (out) *out = m;
        return m.score - 1.35 * std::abs(m.offset);
    };

    double best = -1e30, refined = 0.0;
    if (g_haveLastNeedleAngle) {
        for (int k = -20; k <= 20; k++) {
            const double candidate = g_lastNeedleAngle + k * 0.20;
            const double score = objective(candidate);
            if (score > best) { best = score; refined = candidate; }
        }
        if (best < 3.0) g_haveLastNeedleAngle = false;
    }
    if (!g_haveLastNeedleAngle) {
        best = -1e30;
        int bestDeg = 0;
        for (int deg = 0; deg < 360; deg++) {
            const double score = objective((double)deg);
            if (score > best) { best = score; bestDeg = deg; }
        }
        if (best < 3.0) return false;
        refined = (double)bestDeg;
    }
    const double coarse = refined;
    best = -1e30;
    for (int k = -20; k <= 20; k++) {
        const double candidate = coarse + k * 0.01;
        const double score = objective(candidate);
        if (score > best) { best = score; refined = candidate; }
    }
    if (best < 3.0) return false;

    BladeMeasure center = measure(refined);
    if (center.weight > 1.0 && center.radius > 1.0)
        refined += std::atan2(center.offset, center.radius) * 180.0 / PI;
    outAngle = WrapPositive(refined);
    g_lastNeedleAngle = outAngle;
    g_haveLastNeedleAngle = true;
    return true;
}

static double AngleToRPM(double angle) {
    if (!g_rpmReady || g_sweepSpan <= 0) return 0.0;
    double position = WrapPositive(g_sweepDir * (angle - g_zeroAngle));
    if (position <= 2.0) return 0.0;

    double previousPosition = 0.0;
    double previousRPM = 0.0;
    for (int i = 1; i <= 22; i++) {
        double tickPosition = WrapPositive(g_sweepDir * (g_tickAngles[i] - g_zeroAngle));
        if (tickPosition <= previousPosition) continue;
        if (position <= tickPosition) {
            double f = (position - previousPosition) / (tickPosition - previousPosition);
            return previousRPM + f * 500.0;
        }
        previousPosition = tickPosition;
        previousRPM = i * 500.0;
    }
    return 11000.0;
}

static void SendShiftPulseNonBlocking(ULONGLONG nowMs) {
    const int vk = g_shiftKeyVk.load(std::memory_order_relaxed);
    if (vk <= 0 || vk > 255) return;

    const int prevVk = g_pendingKeyUpVk.exchange(0, std::memory_order_relaxed);
    if (prevVk > 0) {
        const UINT prevScan = MapVirtualKeyW(static_cast<UINT>(prevVk), MAPVK_VK_TO_VSC_EX);
        const DWORD prevFlags = prevScan
            ? (KEYEVENTF_SCANCODE | (HIBYTE(prevScan) ? KEYEVENTF_EXTENDEDKEY : 0)) : 0;
        INPUT up{};
        up.type = INPUT_KEYBOARD;
        up.ki.wVk = prevScan ? 0 : static_cast<WORD>(prevVk);
        up.ki.wScan = prevScan ? LOBYTE(prevScan) : 0;
        up.ki.dwFlags = prevFlags | KEYEVENTF_KEYUP;
        up.ki.dwExtraInfo = 0x47454152;
        SendInput(1, &up, sizeof(INPUT));
    }

    const UINT scanCode = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    const DWORD keyFlags = scanCode
        ? (KEYEVENTF_SCANCODE | (HIBYTE(scanCode) ? KEYEVENTF_EXTENDEDKEY : 0)) : 0;

    INPUT down{};
    down.type = INPUT_KEYBOARD;
    down.ki.wVk = scanCode ? 0 : static_cast<WORD>(vk);
    down.ki.wScan = scanCode ? LOBYTE(scanCode) : 0;
    down.ki.dwFlags = keyFlags;
    down.ki.dwExtraInfo = 0x47454152;

    SendInput(1, &down, sizeof(INPUT));
    const ULONGLONG holdMs = (ULONGLONG)std::clamp(g_pressDurationMs, 1.0, 5000.0);
    g_pendingKeyUpAtMs.store(nowMs + holdMs, std::memory_order_relaxed);
    g_pendingKeyUpVk.store(vk, std::memory_order_relaxed);
}

static void ProcessPendingKeyRelease(ULONGLONG nowMs) {
    const ULONGLONG releaseAt = g_pendingKeyUpAtMs.load(std::memory_order_relaxed);
    if (releaseAt > 0 && nowMs >= releaseAt) {
        const int vk = g_pendingKeyUpVk.exchange(0, std::memory_order_relaxed);
        g_pendingKeyUpAtMs.store(0, std::memory_order_relaxed);
        if (vk > 0) {
            const UINT scanCode = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
            const DWORD keyFlags = scanCode
                ? (KEYEVENTF_SCANCODE | (HIBYTE(scanCode) ? KEYEVENTF_EXTENDEDKEY : 0)) : 0;
            INPUT up{};
            up.type = INPUT_KEYBOARD;
            up.ki.wVk = scanCode ? 0 : static_cast<WORD>(vk);
            up.ki.wScan = scanCode ? LOBYTE(scanCode) : 0;
            up.ki.dwFlags = keyFlags | KEYEVENTF_KEYUP;
            up.ki.dwExtraInfo = 0x47454152;
            SendInput(1, &up, sizeof(INPUT));
        }
    }
}

static void ProcessFrameCaptured() {
    if (!g_haveROI) return;
    if (!g_geometryReady) FindDialGeometry();
    double a = 0.0;
    if (g_geometryReady && DetectNeedle(a)) {
        g_angle = a;
        if (!g_haveZero) {
            g_zeroAngle = a;
            g_haveZero = true;
            g_ticksReady = false;
            Status(L"Zero needle position locked. Detecting 22 scale marks...");
        }
        if (g_haveZero && !g_ticksReady) {
            g_ticksReady = DetectMajorTicks();
            if (g_ticksReady) {
                g_rpmReady = true;
                Status(L"22 scale marks detected (500–11000 RPM). Confirm at 0 RPM.");
            }
        }
        if (g_rpmReady) {
            g_rpm = AngleToRPM(a);
            if (g_tracking) {
                LARGE_INTEGER qpc{}; QueryPerformanceCounter(&qpc);
                static LARGE_INTEGER freq{}; if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
                const ULONGLONG nowMs = (ULONGLONG)((qpc.QuadPart * 1000) / freq.QuadPart);
                if (g_startWasDetected.load(std::memory_order_relaxed) &&
                    g_startDetectedAtMs.load(std::memory_order_relaxed) == 0) {
                    g_startDetectedAtMs.store(nowMs, std::memory_order_relaxed);
                }

                if (g_shiftStage >= g_activeGearCount) {
                    if (g_cycleCompleteAt == 0) g_cycleCompleteAt = nowMs;
                    if (nowMs - g_cycleCompleteAt >= 3000) {
                        g_shiftStage = 0; g_stageArmed = false; g_thresholdCrossStreak = 0;
                        g_cycleCompleteAt = 0;
                        g_startWasDetected.store(false, std::memory_order_relaxed);
                        g_startDetectedAtMs.store(0, std::memory_order_relaxed);
                        g_startIndicatorActive.store(false, std::memory_order_relaxed);
                        g_waitForStartClear.store(true, std::memory_order_relaxed);
                    }
                } else if (g_startWasDetected.load(std::memory_order_relaxed) &&
                           nowMs >= g_startDetectedAtMs.load(std::memory_order_relaxed) + (ULONGLONG)g_startDelayMs) {
                    const double threshold = g_thresholds[g_shiftStage];
                    if (!g_stageArmed && g_rpm < threshold) {
                        g_stageArmed = true;
                        g_thresholdCrossStreak = 0;
                    }
                    if (g_stageArmed && g_rpm >= threshold) ++g_thresholdCrossStreak;
                    else if (g_rpm < threshold) g_thresholdCrossStreak = 0;
                    if (g_stageArmed && g_thresholdCrossStreak >= 2) {
                        SendShiftPulseNonBlocking(nowMs);
                        ++g_shiftStage;
                        g_stageArmed = false;
                        g_thresholdCrossStreak = 0;
                        if (g_shiftStage >= g_activeGearCount) {
                            g_cycleCompleteAt = nowMs;
                            Status(L"All gears shifted. Waiting for next start.");
                        }
                    }
                }
            }
        }
    }
}

static void AnalysisWorker() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    FastCapture capture;
    StartAreaCapture startCapture;
    if (!capture.Init()) {
        Status(L"Failed to initialize screen capture.");
        g_workerRunning = false;
        return;
    }
    ULONGLONG fpsWindow = GetTickCount64();
    int frames = 0;
    ULONGLONG lastStartCheck = 0;
    int startPositiveStreak = 0, startNegativeStreak = 0;
    std::vector<Pixel> captured((size_t)ROI_W * ROI_H);

    while (!g_workerStop.load(std::memory_order_relaxed)) {
        LARGE_INTEGER qpcNow{};
        QueryPerformanceCounter(&qpcNow);
        static LARGE_INTEGER qpcFreq{};
        if (qpcFreq.QuadPart == 0) QueryPerformanceFrequency(&qpcFreq);
        const ULONGLONG nowMs = (ULONGLONG)((qpcNow.QuadPart * 1000) / qpcFreq.QuadPart);
        ProcessPendingKeyRelease(nowMs);

        int x = 0, y = 0;
        bool active = false;
        bool trackingNow = false;
        bool startAlreadyLatched = false;
        {
            std::lock_guard<std::mutex> lock(g_dataMutex);
            active = g_haveROI;
            trackingNow = g_tracking;
            startAlreadyLatched = g_startWasDetected.load(std::memory_order_relaxed);
            if (active) { x = g_roi.left; y = g_roi.top; }
        }

        const ULONGLONG startNow = GetTickCount64();
        const bool needStartCheck = !trackingNow || !startAlreadyLatched || g_waitForStartClear.load(std::memory_order_relaxed);
        if (needStartCheck && startNow - lastStartCheck >= 60) {
            lastStartCheck = startNow;
            bool matched = false;
            if (g_startConfigured.load(std::memory_order_relaxed)) {
                RECT sr{};
                std::vector<COLORREF> tpl;
                {
                    std::lock_guard<std::mutex> lock(g_dataMutex);
                    sr = g_startRoi;
                    tpl = g_startTemplate;
                }
                const int sw = sr.right - sr.left, sh = sr.bottom - sr.top;
                if (sw > 0 && sh > 0 && tpl.size() == (size_t)sw * sh)
                    matched = startCapture.Match(sr.left, sr.top, sw, sh, tpl);
            }
            if (g_waitForStartClear.load(std::memory_order_relaxed)) {
                startPositiveStreak = 0;
                if (!matched) ++startNegativeStreak; else startNegativeStreak = 0;
                if (startNegativeStreak >= 4) {
                    g_waitForStartClear.store(false, std::memory_order_relaxed);
                    g_startIndicatorActive.store(false, std::memory_order_relaxed);
                    startNegativeStreak = 0;
                }
            } else {
                if (matched) { ++startPositiveStreak; startNegativeStreak = 0; }
                else { ++startNegativeStreak; startPositiveStreak = 0; }
                if (startPositiveStreak >= 2) {
                    g_startIndicatorActive.store(true, std::memory_order_relaxed);
                    if (!g_startWasDetected.exchange(true, std::memory_order_relaxed)) {
                        g_startDetectedAtMs.store(nowMs, std::memory_order_relaxed);
                    }
                } else if (startNegativeStreak >= 4) {
                    g_startIndicatorActive.store(false, std::memory_order_relaxed);
                }
            }
        } else if (!g_startConfigured.load(std::memory_order_relaxed)) {
            startPositiveStreak = 0;
            startNegativeStreak = 3;
            g_startIndicatorActive.store(false, std::memory_order_relaxed);
        }

        bool needCalib = false;
        {
            std::lock_guard<std::mutex> lock(g_dataMutex);
            needCalib = active && !g_ticksReady;
        }

        if (active) {
            const CaptureResult capRes = capture.Capture(captured, x, y, needCalib);
            if (capRes == CaptureResult::NewFrame) {
                bool processed = false;
                {
                    std::lock_guard<std::mutex> lock(g_dataMutex);
                    if (g_haveROI && g_roi.left == x && g_roi.top == y) {
                        std::memcpy(g_frame.data(), captured.data(), (size_t)ROI_W * ROI_H * sizeof(Pixel));
                        ProcessFrameCaptured();
                        processed = true;
                    }
                }
                if (processed) ++frames;
                if (needCalib) Sleep(8); // Give calibration clean, unhurried frames
            } else if (capRes == CaptureResult::UnchangedFrame) {
                // Screen image has not changed yet; yield briefly without Sleep(1) planner lag
                _mm_pause();
            } else {
                SwitchToThread();
            }
        } else {
            SwitchToThread();
        }

        ULONGLONG ms = GetTickCount64();
        if (ms - fpsWindow >= 1000) {
            { std::lock_guard<std::mutex> lock(g_dataMutex); g_analysisFps = frames; }
            frames = 0;
            fpsWindow = ms;
            if (g_main) PostMessageW(g_main, WM_APP_REFRESH, 0, 0);
        }
    }
    ProcessPendingKeyRelease(GetTickCount64() + 10000);
    startCapture.Close();
    capture.Close();
    g_workerRunning = false;
}

bool CopyPreviewData(std::vector<Pixel>& frame, int& cx, int& cy, int& radius,
                     std::array<double, 23>& ticks, bool& geometryReady,
                     bool& ticksReady, double& needleAngle, bool& haveNeedle) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    frame = g_frame;
    cx = g_cx; cy = g_cy; radius = g_radius;
    ticks = g_tickAngles;
    geometryReady = g_geometryReady;
    ticksReady = g_ticksReady;
    needleAngle = g_angle;
    haveNeedle = g_haveLastNeedleAngle;
    return g_haveROI && frame.size() == (size_t)ROI_W * ROI_H;
}

void GetDiagnostics(double& rpm, int& analysisFps, bool& calibrated, bool& tracking) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    rpm = g_rpm;
    analysisFps = g_analysisFps;
    calibrated = g_rpmReady;
    tracking = g_tracking;
}

bool GetCalibration(int& cx, int& cy, int& radius, double& zeroAngle,
                    double& sweepSpan, int& sweepDir,
                    std::array<double, 23>& tickAngles) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    if (!g_rpmReady || !g_geometryReady || !g_haveZero || !g_ticksReady || g_sweepSpan <= 0.0) return false;
    cx = g_cx; cy = g_cy; radius = g_radius; zeroAngle = g_zeroAngle;
    sweepSpan = g_sweepSpan; sweepDir = g_sweepDir; tickAngles = g_tickAngles;
    return true;
}

bool RestoreCalibration(int cx, int cy, int radius, double zeroAngle,
                        double sweepSpan, int sweepDir,
                        const std::array<double, 23>& tickAngles) {
    if (cx < 0 || cx >= ROI_W || cy < 0 || cy >= ROI_H || radius < 20 || radius > 140 ||
        !std::isfinite(zeroAngle) || !std::isfinite(sweepSpan) || sweepSpan <= 0.0 || sweepSpan >= 360.0 ||
        (sweepDir != 1 && sweepDir != -1)) return false;
    for (int i = 1; i <= 22; i++)
        if (!std::isfinite(tickAngles[i]) || tickAngles[i] < 0.0 || tickAngles[i] >= 360.0) return false;
    std::lock_guard<std::mutex> lock(g_dataMutex);
    g_cx = cx; g_cy = cy; g_radius = radius; g_zeroAngle = WrapPositive(zeroAngle);
    g_sweepSpan = sweepSpan; g_sweepDir = sweepDir; g_tickAngles = tickAngles;
    g_tickAngles[0] = g_zeroAngle;
    g_geometryReady = true; g_haveZero = true; g_ticksReady = true; g_rpmReady = true;
    g_tickMasks.fill(TickMask{});
    g_haveLastNeedleAngle = false;
    g_rpm = 0.0;
    return true;
}

bool IsStartActive() { return g_startWasDetected.load(std::memory_order_relaxed); }

int CurrentShiftStage() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    return std::max(0, std::min(g_shiftStage, g_activeGearCount - 1));
}

void SetStartIndicator(int x, int y, int w, int h, const std::vector<COLORREF>& tpl) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    const bool same = g_startConfigured.load(std::memory_order_relaxed) &&
        g_startRoi.left == x && g_startRoi.top == y &&
        g_startRoi.right == x + w && g_startRoi.bottom == y + h &&
        g_startTemplate == tpl;
    if (same) return;
    g_startRoi = {x, y, x + w, y + h};
    g_startTemplate = tpl;
    g_startConfigured = (w > 0 && h > 0 && tpl.size() == (size_t)w * h);
    g_startIndicatorActive = false;
    g_startWasDetected = false;
    g_startDetectedAtMs.store(0, std::memory_order_relaxed);
    g_waitForStartClear.store(false, std::memory_order_relaxed);
    g_cycleCompleteAt = 0;
}


void InvalidateCalibration() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    g_geometryReady = false; g_haveZero = false; g_rpmReady = false; g_ticksReady = false;
    g_haveLastNeedleAngle = false; g_rpm = 0.0; g_tickAngles.fill(0.0);
    g_tickMasks.fill(TickMask{});
}

void ResetROI() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    g_haveROI = false; g_geometryReady = false; g_haveZero = false; g_rpmReady = false; g_ticksReady = false;
    g_haveLastNeedleAngle = false; g_tracking = false; g_shiftStage = 0; g_stageArmed = false; g_thresholdCrossStreak = 0;
    g_startWasDetected.store(false, std::memory_order_relaxed);
    g_startDetectedAtMs.store(0, std::memory_order_relaxed);
    g_waitForStartClear.store(false, std::memory_order_relaxed);
    g_cycleCompleteAt = 0;
}

void ConfigureROI(int x, int y) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    if (g_haveROI && g_roi.left == x && g_roi.top == y) return;
    g_roi = { x, y, x + ROI_W, y + ROI_H };
    g_haveROI = true;
    g_geometryReady = false;
    g_haveZero = false;
    g_rpmReady = false;
    g_ticksReady = false;
    g_haveLastNeedleAngle = false;
    g_tracking = false;
    g_startWasDetected.store(false, std::memory_order_relaxed);
    g_startDetectedAtMs.store(0, std::memory_order_relaxed);
    g_waitForStartClear.store(false, std::memory_order_relaxed);
    g_cycleCompleteAt = 0;
    g_shiftStage = 0;
    g_stageArmed = false;
    g_thresholdCrossStreak = 0;
    { std::lock_guard<std::mutex> statusLock(g_statusMutex);
      g_statusText = L"Tachometer area selected. Keep needle at 0 RPM."; }
}

void SetStartDelay(double value) { std::lock_guard<std::mutex> lock(g_dataMutex); g_startDelayMs = std::clamp(value, 0.0, 60000.0); }
void SetGearCount(int value) { std::lock_guard<std::mutex> lock(g_dataMutex); g_activeGearCount = std::clamp(value, 1, 10); }
void SetThresholds(const std::array<double, 10>& values) {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    g_thresholds = values;
}
void SetShiftKey(int vk) {
    g_shiftKeyVk.store(vk, std::memory_order_relaxed);
}

void StartWorker() {
    if (g_workerRunning.load()) return;
    if (g_worker.joinable()) g_worker.join();
    g_workerStop = false;
    g_workerRunning = true;
    g_worker = std::thread(AnalysisWorker);
}

void StopWorker() {
    g_workerStop = true;
    if (g_worker.joinable()) g_worker.join();
    g_workerRunning = false;
}

bool StartShifting() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    if (!g_haveROI) return false;
    g_tracking = true;
    const bool startWasAlreadyDetected = g_startWasDetected.load(std::memory_order_relaxed);
    const bool detectedNow = !g_startConfigured.load(std::memory_order_relaxed) ||
        startWasAlreadyDetected || g_startIndicatorActive.load(std::memory_order_relaxed);
    g_startWasDetected.store(detectedNow, std::memory_order_relaxed);
    LARGE_INTEGER qpc{}; QueryPerformanceCounter(&qpc); static LARGE_INTEGER freq{}; if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    const ULONGLONG nowMs = (ULONGLONG)((qpc.QuadPart * 1000) / freq.QuadPart);
    if (detectedNow) {
        if (g_startDetectedAtMs.load(std::memory_order_relaxed) == 0)
            g_startDetectedAtMs.store(nowMs, std::memory_order_relaxed);
    } else {
        g_startDetectedAtMs.store(0, std::memory_order_relaxed);
    }
    g_shiftStage = 0;
    g_stageArmed = true;
    g_thresholdCrossStreak = 0;
    g_cycleCompleteAt = 0;
    g_waitForStartClear.store(false, std::memory_order_relaxed);
    return true;
}

void StopShifting() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    g_tracking = false;
    g_shiftStage = 0;
    g_stageArmed = false;
    g_thresholdCrossStreak = 0;
    g_cycleCompleteAt = 0;
    g_waitForStartClear.store(false, std::memory_order_relaxed);
    g_startWasDetected.store(false, std::memory_order_relaxed);
    g_startDetectedAtMs.store(0, std::memory_order_relaxed);
}

bool IsTracking() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    return g_tracking;
}


bool HasROI() {
    std::lock_guard<std::mutex> lock(g_dataMutex);
    return g_haveROI;
}


} // namespace NeedleEngine
