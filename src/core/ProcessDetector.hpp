#pragma once

#include <optional>
#include "Common.hpp"

namespace aio {

    /**
     * @brief Der "Process Detector" findet Spiele autonom durch Verhaltensanalyse.
     * @author @senior-architect @security-auditor
     */
    class ProcessDetector {
    public:
        ProcessDetector() = default;
        ~ProcessDetector() = default;

        /**
         * @brief Sucht nach einem aktiven Spielprozess.
         * @return Die ProcessID, falls ein Spiel sicher identifiziert wurde.
         */
        std::optional<ProcessID> FindActiveGame();

    private:
        /**
         * @brief Prüft, ob ein Prozess Merkmale einer Game-Engine (Unity, Unreal, Source) besitzt.
         */
        bool HasGameSignature(ProcessID pid);

        /**
         * @brief Filtert Windows-Systemprozesse (Explorer, Chrome, TaskMgr) aus.
         */
        bool IsBlacklisted(const std::string& processName);
    };

}
