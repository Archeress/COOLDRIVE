#pragma once

#include "Common.hpp"
#include <thread>
#include <mutex>
#include <atomic>
#include <unordered_map>
#include <vector>
#include <string>
#include <memory>
#include <chrono>

// Vorwärtsdeklarationen
namespace aio {
    class MemoryEngine;
    class VisualAgent;
    class OllamaClient;
}

namespace aio {

    /**
     * @brief Der "Logic Hub" ist der intelligente Controller, der Vision und Memory verbindet.
     * Nutzt einen dedizierten Worker-Thread, um UI-Lags und Game-Crashes bei Scans zu verhindern.
     * Enthält jetzt KI-Unterstützung für intelligente Cheat-Vorschläge.
     * @author @backend-architect @senior-architect
     */
    class LogicHub {
    public:
        LogicHub(MemoryEngine& memory, VisualAgent& vision);
        ~LogicHub();

        /**
         * @brief Wird in jedem Frame des Main-Loops aufgerufen.
         * Synchronisiert nur den UI-Status mit dem Worker-Thread.
         */
        void Update();

        /**
         * @brief Startet den Mapping-Prozess ("Calibration Phase") für ein HUD-Element.
         * @param label Das Label (z. B. "Health") des zu findenden Werts.
         */
        void StartMapping(const std::string& label);

        /**
         * @brief Aktiviert/Deaktiviert einen Cheat für ein bestimmtes Element.
         */
        void ToggleInfinite(const std::string& label, bool isInfinite);

        /**
         * @brief Fordert KI-gestützte Cheat-Vorschläge an
         */
        void RequestAISuggestions(bool force = false);
        void SetVisionCalibration(const std::string& label, const VisionProfile& profile, bool persistNow);
        std::unordered_map<std::string, VisionProfile> GetVisionCalibrations();
        void SaveVisionCalibrationForCurrentGame();

    private:
        MemoryEngine& m_memory;
        VisualAgent& m_vision;
        std::unique_ptr<OllamaClient> m_ollamaClient;

        std::unordered_map<std::string, bool> m_isInfiniteActive;
        std::unordered_map<std::string, std::vector<Address>> m_candidateAddresses;
        std::unordered_map<std::string, Address> m_lockedAddresses;
        std::unordered_map<std::string, int> m_lastSeenValue;

        // Background Worker zur Trennung von UI und schwerer Scan-Logik
        std::thread m_workerThread;
        std::mutex m_logicMutex;
        std::atomic<bool> m_workerRunning;

        // KI-spezifische Mitglieder
        mutable std::mutex m_aiMutex;
        std::vector<std::string> m_aiSuggestions;
        std::chrono::time_point<std::chrono::steady_clock> m_lastAIRequest;
        static constexpr std::chrono::minutes AI_REQUEST_INTERVAL{30}; // Alle 30 Minuten neue KI-Anfrage
        std::atomic<bool> m_aiRequestPending{false};
        std::atomic<bool> m_aiBusy{false};
        std::vector<std::string> m_mappingQueue;

        void WorkerLoop();
        void RunAISuggestionTask();
        void CollectValueStatistics();

    public:
        // Öffentliche Methode zum Abrufen der KI-Vorschläge für das Overlay
        std::vector<std::string> GetAISuggestions() const;
    };

}
