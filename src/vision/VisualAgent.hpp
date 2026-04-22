#pragma once

#include "Common.hpp"
#include <unordered_map>

// Diese Header werden für die KI-Inferenz benötigt
// #include <onnxruntime_cxx_api.h>

namespace aio {

    // VisualAgent nutzt HUDElement aus Common.hpp

    class VisualAgent {
    public:
        VisualAgent() = default;
        ~VisualAgent() = default;

        /**
         * @brief Initialisiert das KI-Modell (YOLO11 ONNX).
         */
        bool InitializeModel(const std::string& modelPath);

        /**
         * @brief Macht einen Screenshot des Spiels (via DXGI) und erkennt HUD-Elemente.
         * @return Liste der aktuell sichtbaren HUD-Daten.
         */
        std::vector<HUDElement> DetectHUD();

        /**
         * @brief Fokussiert ein bestimmtes Element (z. B. nur HP) für schnellere Erkennung.
         */
        HUDElement GetElement(const std::string& label);
        void LoadProfileForGame(const std::string& gameName);
        void SaveProfileForGame(const std::string& gameName);
        void SetCalibration(const std::string& label, const VisionProfile& profile);
        std::unordered_map<std::string, VisionProfile> GetCalibrationSnapshot() const;

    private:
        struct CapturedFrame {
            int width = 0;
            int height = 0;
            std::vector<uint8_t> pixels; // BGRA
        };

        bool CaptureTargetWindow(CapturedFrame& frame) const;
        std::optional<HUDElement> DetectBarElement(const CapturedFrame& frame, const std::string& label) const;
        std::optional<HUDElement> DetectNumericElement(const CapturedFrame& frame, const std::string& label) const;
        bool ReadIntegerFromROI(
            const CapturedFrame& frame,
            int left,
            int top,
            int right,
            int bottom,
            bool preferYellow,
            int& outValue,
            float& outConfidence) const;
        std::pair<int, float> RecognizeDigit5x7(const std::vector<uint8_t>& grid) const;
        std::unordered_map<std::string, VisionProfile> m_profiles;
        std::string m_profileGame;
    };

}
