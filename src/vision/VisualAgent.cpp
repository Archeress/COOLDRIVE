#include "VisualAgent.hpp"
#include "core/Database.hpp"
#include <windows.h>
#include <iostream>
#include <algorithm>
#include <array>
#include <vector>
#include <string>
#include <cstring>

namespace aio {

namespace {
struct RGBRule {
    int rMin;
    int gMin;
    int bMin;
    int dominantBoost;
};

bool IsColorMatch(uint8_t b, uint8_t g, uint8_t r, const RGBRule& rule, int dominantChannel) {
    if (r < rule.rMin || g < rule.gMin || b < rule.bMin) return false;
    switch (dominantChannel) {
        case 0: return (r > g + rule.dominantBoost) && (r > b + rule.dominantBoost);
        case 1: return (g > r + rule.dominantBoost) && (g > b + rule.dominantBoost);
        case 2: return (b > r + rule.dominantBoost) && (b > g + rule.dominantBoost);
        default: return false;
    }
}

std::vector<uint8_t> DigitPattern(const std::array<const char*, 7>& rows) {
    std::vector<uint8_t> out(35, 0);
    for (int y = 0; y < 7; ++y) {
        for (int x = 0; x < 5; ++x) {
            out[y * 5 + x] = rows[y][x] == '1' ? 1 : 0;
        }
    }
    return out;
}
} // namespace

bool VisualAgent::InitializeModel(const std::string& modelPath) {
    std::cout << "[Vision] Runtime capture + OCR detector active (model hint: " << modelPath << ")" << std::endl;
    return true;
}

void VisualAgent::LoadProfileForGame(const std::string& gameName) {
    m_profileGame = gameName;
    m_profiles.clear();
    auto loaded = DatabaseManager::LoadVisionProfiles(gameName);
    for (const auto& [label, profile] : loaded) {
        m_profiles[label] = profile;
    }
}

void VisualAgent::SaveProfileForGame(const std::string& gameName) {
    if (gameName.empty()) return;
    DatabaseManager::SaveVisionProfiles(gameName, m_profiles);
}

void VisualAgent::SetCalibration(const std::string& label, const VisionProfile& profile) {
    m_profiles[label] = profile;
}

std::unordered_map<std::string, VisionProfile> VisualAgent::GetCalibrationSnapshot() const {
    return m_profiles;
}

bool VisualAgent::CaptureTargetWindow(CapturedFrame& frame) const {
    HWND target = aio::state.targetWindow;
    if (!IsWindow(target)) return false;

    RECT rc{};
    if (!GetClientRect(target, &rc)) return false;
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    if (width < 200 || height < 120) return false;

    POINT clientOrigin{0, 0};
    if (!ClientToScreen(target, &clientOrigin)) return false;

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    if (!screenDC || !memDC) {
        if (memDC) DeleteDC(memDC);
        if (screenDC) ReleaseDC(nullptr, screenDC);
        return false;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);
        return false;
    }

    HGDIOBJ old = SelectObject(memDC, bmp);
    BOOL ok = BitBlt(memDC, 0, 0, width, height, screenDC, clientOrigin.x, clientOrigin.y, SRCCOPY | CAPTUREBLT);

    frame.width = width;
    frame.height = height;
    frame.pixels.clear();

    if (ok) {
        frame.pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
        memcpy(frame.pixels.data(), bits, frame.pixels.size());
    }

    SelectObject(memDC, old);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
    return ok && !frame.pixels.empty();
}

std::optional<HUDElement> VisualAgent::DetectBarElement(const CapturedFrame& frame, const std::string& label) const {
    float x0 = 0.02f, x1 = 0.38f, y0 = 0.04f, y1 = 0.13f;
    RGBRule rule{40, 40, 40, 18};
    int dominantChannel = 0;

    if (label == "Stamina") {
        y0 = 0.13f; y1 = 0.22f;
        dominantChannel = 1;
    } else if (label == "Mana") {
        y0 = 0.22f; y1 = 0.31f;
        dominantChannel = 2;
    }
    if (auto it = m_profiles.find(label); it != m_profiles.end()) {
        x0 = it->second.x;
        y0 = it->second.y;
        x1 = it->second.x + it->second.w;
        y1 = it->second.y + it->second.h;
    }

    int left = static_cast<int>(frame.width * x0);
    int right = static_cast<int>(frame.width * x1);
    int top = static_cast<int>(frame.height * y0);
    int bottom = static_cast<int>(frame.height * y1);
    left = (std::max)(0, left);
    right = (std::min)(frame.width - 1, right);
    top = (std::max)(0, top);
    bottom = (std::min)(frame.height - 1, bottom);
    if (right <= left || bottom <= top) return std::nullopt;

    const int roiW = right - left + 1;
    const int roiH = bottom - top + 1;
    std::vector<int> columnHits(roiW, 0);
    int matchedPixels = 0;

    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(frame.width) + static_cast<size_t>(x)) * 4u;
            const uint8_t b = frame.pixels[idx + 0];
            const uint8_t g = frame.pixels[idx + 1];
            const uint8_t r = frame.pixels[idx + 2];
            if (IsColorMatch(b, g, r, rule, dominantChannel)) {
                columnHits[x - left] += 1;
                matchedPixels += 1;
            }
        }
    }

    if (matchedPixels < roiW * roiH / 50) return std::nullopt;

    const int perColThreshold = (std::max)(2, roiH / 8);
    int activeColumns = 0;
    for (int hits : columnHits) {
        if (hits >= perColThreshold) activeColumns += 1;
    }
    if (activeColumns <= 0) return std::nullopt;

    const float fillRatio = static_cast<float>(activeColumns) / static_cast<float>(roiW);
    int value = (std::clamp)(static_cast<int>(fillRatio * 100.0f), 0, 100);
    float confidence = (std::clamp)(0.55f + 0.45f * (std::min)(1.0f, static_cast<float>(matchedPixels) / static_cast<float>(roiW * roiH)), 0.0f, 1.0f);

    return HUDElement{label, confidence, left, top, roiW, roiH, value};
}

std::pair<int, float> VisualAgent::RecognizeDigit5x7(const std::vector<uint8_t>& grid) const {
    static const std::array<std::vector<uint8_t>, 10> patterns = {
        DigitPattern({"01110","10001","10001","10001","10001","10001","01110"}),
        DigitPattern({"00100","01100","00100","00100","00100","00100","01110"}),
        DigitPattern({"01110","10001","00001","00010","00100","01000","11111"}),
        DigitPattern({"11110","00001","00001","01110","00001","00001","11110"}),
        DigitPattern({"00010","00110","01010","10010","11111","00010","00010"}),
        DigitPattern({"11111","10000","10000","11110","00001","00001","11110"}),
        DigitPattern({"01110","10000","10000","11110","10001","10001","01110"}),
        DigitPattern({"11111","00001","00010","00100","01000","01000","01000"}),
        DigitPattern({"01110","10001","10001","01110","10001","10001","01110"}),
        DigitPattern({"01110","10001","10001","01111","00001","00001","01110"})
    };

    int bestDigit = -1;
    float bestScore = 0.0f;
    for (int d = 0; d <= 9; ++d) {
        int matches = 0;
        for (size_t i = 0; i < 35; ++i) {
            if (grid[i] == patterns[d][i]) matches++;
        }
        float score = static_cast<float>(matches) / 35.0f;
        if (score > bestScore) {
            bestScore = score;
            bestDigit = d;
        }
    }
    return {bestDigit, bestScore};
}

bool VisualAgent::ReadIntegerFromROI(
    const CapturedFrame& frame,
    int left,
    int top,
    int right,
    int bottom,
    bool preferYellow,
    int& outValue,
    float& outConfidence) const {

    left = (std::clamp)(left, 0, frame.width - 1);
    right = (std::clamp)(right, 0, frame.width - 1);
    top = (std::clamp)(top, 0, frame.height - 1);
    bottom = (std::clamp)(bottom, 0, frame.height - 1);
    if (right <= left || bottom <= top) return false;

    const int roiW = right - left + 1;
    const int roiH = bottom - top + 1;
    std::vector<uint8_t> mask(static_cast<size_t>(roiW) * static_cast<size_t>(roiH), 0);

    auto isTextPixel = [&](uint8_t b, uint8_t g, uint8_t r) {
        const int maxc = (std::max)({static_cast<int>(r), static_cast<int>(g), static_cast<int>(b)});
        const int minc = (std::min)({static_cast<int>(r), static_cast<int>(g), static_cast<int>(b)});
        const int sat = maxc - minc;
        if (preferYellow) {
            return (r > 150 && g > 130 && b < 130 && r >= g);
        }
        return (maxc > 165 && sat < 70) || (r > 180 && g > 180 && b > 180);
    };

    for (int y = 0; y < roiH; ++y) {
        for (int x = 0; x < roiW; ++x) {
            const int fx = left + x;
            const int fy = top + y;
            const size_t idx = (static_cast<size_t>(fy) * static_cast<size_t>(frame.width) + static_cast<size_t>(fx)) * 4u;
            const uint8_t b = frame.pixels[idx + 0];
            const uint8_t g = frame.pixels[idx + 1];
            const uint8_t r = frame.pixels[idx + 2];
            mask[static_cast<size_t>(y) * roiW + x] = isTextPixel(b, g, r) ? 1 : 0;
        }
    }

    std::vector<int> colSums(roiW, 0);
    for (int x = 0; x < roiW; ++x) {
        int sum = 0;
        for (int y = 0; y < roiH; ++y) sum += mask[static_cast<size_t>(y) * roiW + x];
        colSums[x] = sum;
    }

    const int colThreshold = (std::max)(2, roiH / 12);
    std::vector<std::pair<int, int>> boxes;
    int x = 0;
    while (x < roiW) {
        while (x < roiW && colSums[x] < colThreshold) x++;
        if (x >= roiW) break;
        int start = x;
        while (x < roiW && colSums[x] >= colThreshold) x++;
        int end = x - 1;
        if (end - start + 1 >= 3) boxes.emplace_back(start, end);
    }
    if (boxes.empty()) return false;

    int parsedValue = 0;
    int parsedDigits = 0;
    float scoreSum = 0.0f;

    for (const auto& [bx0, bx1] : boxes) {
        int bw = bx1 - bx0 + 1;
        if (bw < 3) continue;

        std::vector<uint8_t> grid(35, 0);
        for (int gy = 0; gy < 7; ++gy) {
            for (int gx = 0; gx < 5; ++gx) {
                int sx0 = bx0 + (gx * bw) / 5;
                int sx1 = bx0 + ((gx + 1) * bw) / 5 - 1;
                int sy0 = (gy * roiH) / 7;
                int sy1 = ((gy + 1) * roiH) / 7 - 1;
                sx0 = (std::clamp)(sx0, bx0, bx1);
                sx1 = (std::clamp)(sx1, bx0, bx1);
                sy0 = (std::clamp)(sy0, 0, roiH - 1);
                sy1 = (std::clamp)(sy1, 0, roiH - 1);
                if (sx1 < sx0 || sy1 < sy0) continue;

                int filled = 0;
                int total = 0;
                for (int py = sy0; py <= sy1; ++py) {
                    for (int px = sx0; px <= sx1; ++px) {
                        filled += mask[static_cast<size_t>(py) * roiW + px];
                        total++;
                    }
                }
                grid[gy * 5 + gx] = (total > 0 && filled * 2 >= total) ? 1 : 0;
            }
        }

        auto [digit, score] = RecognizeDigit5x7(grid);
        if (digit >= 0 && score >= 0.56f) {
            parsedValue = parsedValue * 10 + digit;
            parsedDigits++;
            scoreSum += score;
            if (parsedDigits >= 6) break;
        }
    }

    if (parsedDigits == 0) return false;
    outValue = parsedValue;
    outConfidence = (std::clamp)(scoreSum / static_cast<float>(parsedDigits), 0.0f, 1.0f);
    return true;
}

std::optional<HUDElement> VisualAgent::DetectNumericElement(const CapturedFrame& frame, const std::string& label) const {
    float x0 = 0.70f, x1 = 0.98f, y0 = 0.80f, y1 = 0.98f;
    bool preferYellow = false;

    if (label == "Gold") {
        x0 = 0.66f; x1 = 0.98f; y0 = 0.01f; y1 = 0.14f;
        preferYellow = true;
    } else if (label == "Ammo") {
        x0 = 0.72f; x1 = 0.99f; y0 = 0.82f; y1 = 0.99f;
        preferYellow = false;
    }
    if (auto it = m_profiles.find(label); it != m_profiles.end()) {
        x0 = it->second.x;
        y0 = it->second.y;
        x1 = it->second.x + it->second.w;
        y1 = it->second.y + it->second.h;
        preferYellow = it->second.preferYellow;
    }

    int left = static_cast<int>(frame.width * x0);
    int right = static_cast<int>(frame.width * x1);
    int top = static_cast<int>(frame.height * y0);
    int bottom = static_cast<int>(frame.height * y1);

    int value = 0;
    float confidence = 0.0f;
    if (!ReadIntegerFromROI(frame, left, top, right, bottom, preferYellow, value, confidence)) {
        return std::nullopt;
    }

    if (value <= 0) return std::nullopt;

    int w = right - left + 1;
    int h = bottom - top + 1;
    return HUDElement{label, confidence, left, top, w, h, value};
}

std::vector<HUDElement> VisualAgent::DetectHUD() {
    if (!aio::state.gameAttached) return {};

    CapturedFrame frame;
    if (!CaptureTargetWindow(frame)) {
        return {};
    }

    std::vector<HUDElement> results;
    for (const std::string& label : {"Health", "Stamina", "Mana", "Ammo", "Gold"}) {
        bool numeric = (label == "Ammo" || label == "Gold");
        if (auto it = m_profiles.find(label); it != m_profiles.end()) {
            numeric = it->second.numeric;
        }

        std::optional<HUDElement> maybe;
        if (numeric) {
            maybe = DetectNumericElement(frame, label);
        } else {
            maybe = DetectBarElement(frame, label);
        }

        if (maybe.has_value()) results.push_back(*maybe);
    }

    return results;
}

HUDElement VisualAgent::GetElement(const std::string& label) {
    auto all = DetectHUD();
    for (const auto& el : all) {
        if (el.label == label) return el;
    }
    return {"None", 0.0f, 0, 0, 0, 0, 0};
}

} // namespace aio
