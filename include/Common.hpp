#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <map>
#include <optional>
namespace aio {
    class MemoryEngine;

    /**
     * @brief Typsichere Aliase für plattformspezifische Speicherzugriffe.
     */
    using Address = uintptr_t;
    using ProcessID = uint32_t;

    /**
     * @brief Struktur für Speicher-Offsets und Modulnamen.
     */
    struct OffsetInfo {
        char moduleName[64];
        Address offset;
        std::string label;
    };

    /**
     * @brief Struktur für erkannte Cheat-Variablen im Speicher.
     * Unterstützt verschiedene Datentypen durch Wert-Variante.
     */
    struct CheatInfo {
        uintptr_t offset;
        std::string type;  // "int", "float", "byte", "bytes", "string", etc.
        union {
            int intValue;
            float floatValue;
            uint8_t byteValue;
            // Für komplexere Typen könnten wir hier einen Pointer hinzufügen
        } value;
        bool isInitialized = false;
        float lastValue = 0.0f; // Für Tracking von Änderungen
    };

    /**
     * @brief Struktur für durch Vision erkannte HUD-Elemente.
     */
    struct HUDElement {
        std::string label;
        float confidence;
        int x, y, w, h;
        int value;
    };

    struct VisionProfile {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.2f;
        float h = 0.1f;
        bool numeric = false;
        bool preferYellow = false;
    };

    /**
     * @brief Hilfsparameter für die Fenstersuche.
     */
    struct Params {
        ProcessID pid;
        HWND hwnd;
    };

    /**
     * @brief Zentraler, thread-sicherer Zustand für den gesamten Trainer.
     */
    struct GlobalState {
        // App State
        std::atomic<bool> isRunning = true;
        std::atomic<bool> gameAttached = false;
        
        // Target Info
        DWORD targetPid = 0;
        char targetName[256] = "";
        char targetPath[MAX_PATH] = "";
        HWND targetWindow = NULL;
        
        // UI & Overlay State
        struct { float x, y, z, w; } overlayPos = {0,0,0,0}; // x,y,w,h
        std::atomic<float> scanProgress = 0.0f;
        std::string scanTask = "Initializing...";
        std::mutex logMutex;
        std::vector<std::string> logs;

        // Cheat Database
        std::mutex dbMutex;
        std::map<std::string, CheatInfo> cheatDatabase;
        std::map<std::string, bool> activeToggles;
        std::map<std::string, bool> cheatLocked;
        std::vector<HUDElement> visibleHUD;

        void AddLog(const std::string& msg) {
            std::lock_guard<std::mutex> lock(logMutex);
            logs.push_back(msg);
            if (logs.size() > 50) logs.erase(logs.begin());
        }

        void SetScanTask(const std::string& task) {
            scanTask = task;
        }

        std::string GetScanTask() {
            return scanTask;
        }

        std::map<std::string, CheatInfo> GetDatabaseCache() {
            std::lock_guard<std::mutex> lock(dbMutex);
            return cheatDatabase;
        }

        std::vector<HUDElement> GetVisibleHUD() {
            std::lock_guard<std::mutex> lock(dbMutex);
            return visibleHUD;
        }

        std::vector<std::string> GetLogsCache() {
            std::lock_guard<std::mutex> lock(logMutex);
            return logs;
        }

        bool IsInfiniteActive(const std::string& cheat) {
            std::lock_guard<std::mutex> lock(dbMutex);
            return activeToggles[cheat];
        }

        void SetInfiniteActive(const std::string& cheat, bool active) {
            std::lock_guard<std::mutex> lock(dbMutex);
            activeToggles[cheat] = active;
        }

        // Generische Methode zum Lesen eines Cheat-Werts
        template <typename T>
        std::optional<T> GetCheatValue(const std::string& label) {
            std::lock_guard<std::mutex> lock(dbMutex);
            auto it = cheatDatabase.find(label);
            if (it == cheatDatabase.end() || !it->second.isInitialized) {
                return std::nullopt;
            }

            const CheatInfo& info = it->second;
            if constexpr (std::is_same_v<T, int>) {
                if (info.type == "int") {
                    return info.value.intValue;
                }
            } else if constexpr (std::is_same_v<T, float>) {
                if (info.type == "float") {
                    return info.value.floatValue;
                }
            } else if constexpr (std::is_same_v<T, uint8_t>) {
                if (info.type == "byte") {
                    return info.value.byteValue;
                }
            }
            return std::nullopt;
        }

        // Generische Methode zum Schreiben eines Cheat-Werts
        template <typename T>
        bool SetCheatValue(const std::string& label, T value) {
            std::lock_guard<std::mutex> lock(dbMutex);
            auto it = cheatDatabase.find(label);
            if (it == cheatDatabase.end() || !it->second.isInitialized) {
                return false;
            }

            CheatInfo& info = it->second;
            bool typeMatch = false;

            if constexpr (std::is_same_v<T, int>) {
                typeMatch = (info.type == "int");
                if (typeMatch) {
                    info.value.intValue = value;
                }
            } else if constexpr (std::is_same_v<T, float>) {
                typeMatch = (info.type == "float");
                if (typeMatch) {
                    info.value.floatValue = value;
                }
            } else if constexpr (std::is_same_v<T, uint8_t>) {
                typeMatch = (info.type == "byte");
                if (typeMatch) {
                    info.value.byteValue = value;
                }
            }

            if (typeMatch) {
                // Aktualisiere den letzten bekannten Wert
                if constexpr (std::is_same_v<T, int>) {
                    info.lastValue = static_cast<float>(value);
                } else if constexpr (std::is_same_v<T, float>) {
                    info.lastValue = value;
                } else if constexpr (std::is_same_v<T, uint8_t>) {
                    info.lastValue = static_cast<float>(value);
                }
                return true;
            }

            return false;
        }

        // Bequemlichkeitsfunktionen für gängige Typen
        std::optional<int> GetCheatValueInt(const std::string& label) {
            return GetCheatValue<int>(label);
        }

        std::optional<float> GetCheatValueFloat(const std::string& label) {
            return GetCheatValue<float>(label);
        }

        std::optional<uint8_t> GetCheatValueByte(const std::string& label) {
            return GetCheatValue<uint8_t>(label);
        }

        bool SetCheatValueInt(const std::string& label, int value) {
            return SetCheatValue(label, value);
        }

        bool SetCheatValueFloat(const std::string& label, float value) {
            return SetCheatValue(label, value);
        }

        bool SetCheatValueByte(const std::string& label, uint8_t value) {
            return SetCheatValue(label, value);
        }

        void SetCheatLocked(const std::string& label, bool locked) {
            std::lock_guard<std::mutex> lock(dbMutex);
            cheatLocked[label] = locked;
        }

        void SetVisibleHUD(const std::vector<HUDElement>& hud) {
            std::lock_guard<std::mutex> lock(dbMutex);
            visibleHUD = hud;
        }

        template <typename T>
        void RegisterFoundCheat(const std::string& label, const std::string& type, uintptr_t offset, T initialValue) {
            std::lock_guard<std::mutex> lock(dbMutex);
            CheatInfo info;
            info.offset = offset;
            info.type = type;

            // Wert entsprechend dem Typ setzen
            if constexpr (std::is_same_v<T, int>) {
                info.value.intValue = initialValue;
            } else if constexpr (std::is_same_v<T, float>) {
                info.value.floatValue = initialValue;
            } else if constexpr (std::is_same_v<T, uint8_t>) {
                info.value.byteValue = initialValue;
            }

            info.isInitialized = true;
            cheatDatabase[label] = info;
        }

        // Bequemlichkeitsfunktionen für gängige Typen
        void RegisterFoundCheatInt(const std::string& label, uintptr_t offset, int initialValue) {
            RegisterFoundCheat(label, "int", offset, initialValue);
        }

        void RegisterFoundCheatFloat(const std::string& label, uintptr_t offset, float initialValue) {
            RegisterFoundCheat(label, "float", offset, initialValue);
        }

        void RegisterFoundCheatByte(const std::string& label, uintptr_t offset, uint8_t initialValue) {
            RegisterFoundCheat(label, "byte", offset, initialValue);
        }
    };

    // Globaler Instanz-Pointer (umbenannt zu state für Linter-Fix)
    inline GlobalState state;

    // Für einfachen Zugriff aus Konsolenbefehlen
    inline aio::MemoryEngine* memoryEngine = nullptr;

} // namespace aio
