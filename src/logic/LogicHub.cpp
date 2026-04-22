#include "LogicHub.hpp"
#include "OllamaClient.hpp"
#include <libmem/libmem.hpp>
#include "core/MemoryEngine.hpp"
#include "core/Database.hpp"
#include "vision/VisualAgent.hpp"
#include <chrono>
#include <cstring>
#include <sstream>
#include <unordered_map>
#include <algorithm>
#include <thread>

namespace aio {

LogicHub::LogicHub(MemoryEngine& memory, VisualAgent& vision)
    : m_memory(memory), m_vision(vision), m_workerRunning(true) {
    m_workerThread = std::thread(&LogicHub::WorkerLoop, this);
    m_ollamaClient = std::make_unique<OllamaClient>();
    m_lastAIRequest = std::chrono::steady_clock::now() - AI_REQUEST_INTERVAL;
    m_aiSuggestions = {"AI waiting for first memory profile..."};
}

LogicHub::~LogicHub() {
    m_workerRunning = false;
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void LogicHub::Update() {
    if (!aio::state.gameAttached) return;

    std::lock_guard<std::mutex> lock(m_logicMutex);
    for (const auto& [label, address] : m_lockedAddresses) {
        if (!aio::state.IsInfiniteActive(label)) continue;

        auto floatVal = aio::state.GetCheatValue<float>(label);
        if (floatVal.has_value()) {
            m_memory.Write<float>(address, floatVal.value());
            continue;
        }

        auto intVal = aio::state.GetCheatValueInt(label);
        if (intVal.has_value()) {
            m_memory.Write<int>(address, intVal.value());
            continue;
        }

        auto byteVal = aio::state.GetCheatValueByte(label);
        if (byteVal.has_value()) {
            m_memory.Write<uint8_t>(address, byteVal.value());
        }
    }
}

void LogicHub::StartMapping(const std::string& label) {
    if (!aio::state.gameAttached) {
        aio::state.AddLog("Mapping failed: no game attached.");
        return;
    }

    std::lock_guard<std::mutex> lock(m_logicMutex);
    m_mappingQueue.push_back(label);
    aio::state.AddLog("Mapping queued for HUD element: " + label);
}

void LogicHub::ToggleInfinite(const std::string& label, bool isInfinite) {
    aio::state.SetInfiniteActive(label, isInfinite);
    aio::state.AddLog(std::string("Cheat toggle [") + label + "] => " + (isInfinite ? "ON" : "OFF"));
}

void LogicHub::RequestAISuggestions(bool force) {
    if (force) {
        m_lastAIRequest = std::chrono::steady_clock::now() - AI_REQUEST_INTERVAL;
    }
    m_aiRequestPending = true;
}

void LogicHub::SetVisionCalibration(const std::string& label, const VisionProfile& profile, bool persistNow) {
    {
        std::lock_guard<std::mutex> lock(m_logicMutex);
        m_vision.SetCalibration(label, profile);
    }
    if (persistNow) {
        SaveVisionCalibrationForCurrentGame();
    }
}

std::unordered_map<std::string, VisionProfile> LogicHub::GetVisionCalibrations() {
    std::lock_guard<std::mutex> lock(m_logicMutex);
    return m_vision.GetCalibrationSnapshot();
}

void LogicHub::SaveVisionCalibrationForCurrentGame() {
    if (aio::state.targetName[0] == '\0') return;
    std::lock_guard<std::mutex> lock(m_logicMutex);
    m_vision.SaveProfileForGame(aio::state.targetName);
    aio::state.AddLog("Vision profile saved for game: " + std::string(aio::state.targetName));
}

void LogicHub::RunAISuggestionTask() {
    m_aiBusy = true;

    {
        std::lock_guard<std::mutex> lock(m_aiMutex);
        m_aiSuggestions = {"AI analyzing live memory profile..."};
    }

    std::unordered_map<int, int> frequencies;
    std::vector<Address> addresses;

    {
        std::lock_guard<std::mutex> lock(m_logicMutex);
        for (const auto& [_, candidates] : m_candidateAddresses) {
            for (Address addr : candidates) {
                addresses.push_back(addr);
                if (addresses.size() >= 1000) break;
            }
            if (addresses.size() >= 1000) break;
        }
    }

    auto* process = m_memory.GetProcess();
    if (!process) {
        std::lock_guard<std::mutex> lock(m_aiMutex);
        m_aiSuggestions = {"AI skipped: no process available for value sampling."};
        m_aiBusy = false;
        return;
    }

    for (Address addr : addresses) {
        int value = 0;
        SIZE_T bytesRead = libmem::ReadMemory(process, addr, reinterpret_cast<uint8_t*>(&value), sizeof(value));
        if (bytesRead == sizeof(value)) {
            frequencies[value] += 1;
        }
    }

    std::vector<std::pair<int, int>> valueFrequency;
    valueFrequency.reserve(frequencies.size());
    for (const auto& [value, freq] : frequencies) {
        valueFrequency.emplace_back(value, freq);
    }

    std::sort(valueFrequency.begin(), valueFrequency.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });
    if (valueFrequency.size() > 50) {
        valueFrequency.resize(50);
    }

    std::stringstream context;
    context << "Game=" << aio::state.targetName << ", PID=" << aio::state.targetPid
            << ", LockedSignals=" << m_lockedAddresses.size()
            << ", CandidateValues=" << valueFrequency.size();

    std::vector<std::string> suggestions;
    if (m_ollamaClient && m_ollamaClient->IsAvailable()) {
        suggestions = m_ollamaClient->GetCheatSuggestions(valueFrequency, context.str());
    } else {
        suggestions = {
            "Ollama not reachable.",
            "Start local service: ollama serve",
            "Pull model: ollama pull nemotron-3-super:cloud"
        };
    }

    if (suggestions.empty()) {
        suggestions = {"AI returned no actionable suggestions this cycle."};
    }

    {
        std::lock_guard<std::mutex> lock(m_aiMutex);
        m_aiSuggestions = suggestions;
    }

    m_lastAIRequest = std::chrono::steady_clock::now();
    m_aiBusy = false;
}

void LogicHub::WorkerLoop() {
    while (m_workerRunning) {
        if (!aio::state.gameAttached) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            continue;
        }

        static std::string lastAttachedGame;
        {
            std::lock_guard<std::mutex> lock(m_logicMutex);
            if (aio::state.targetName != lastAttachedGame) {
                auto loaded = DatabaseManager::LoadOffsets(aio::state.targetName);
                m_vision.LoadProfileForGame(aio::state.targetName);
                auto proc = libmem::GetProcess(aio::state.targetPid);
                if (proc) {
                    auto modules = libmem::EnumModules(&*proc);
                    if (modules) {
                        for (const auto& [label, info] : loaded) {
                            for (const auto& mod : *modules) {
                                if (std::string(mod.name) == info.moduleName) {
                                    m_lockedAddresses[label] = mod.base + info.offset;
                                    aio::state.SetCheatLocked(label, true);
                                }
                            }
                        }
                    }
                }
                lastAttachedGame = aio::state.targetName;
            }
        }

        auto visibleHUD = m_vision.DetectHUD();
        aio::state.SetVisibleHUD(visibleHUD);

        std::vector<std::string> queuedMappings;
        {
            std::lock_guard<std::mutex> lock(m_logicMutex);
            queuedMappings.swap(m_mappingQueue);
        }

        for (const auto& label : queuedMappings) {
            HUDElement element = m_vision.GetElement(label);
            if (element.label == "None") {
                aio::state.AddLog("Mapping skipped: HUD element not detected [" + label + "]");
                continue;
            }

            aio::state.AddLog("Manual mapping started: " + label + " value=" + std::to_string(element.value));
            auto found = m_memory.ScanForValue<int>(element.value, "Manual map [" + label + "]");

            std::lock_guard<std::mutex> lock(m_logicMutex);
            m_candidateAddresses[label] = found;
            m_lastSeenValue[label] = element.value;
            aio::state.AddLog("Manual mapping candidates [" + label + "]: " + std::to_string(found.size()));
        }

        for (const auto& element : visibleHUD) {
            std::unique_lock<std::mutex> lock(m_logicMutex);
            if (m_lockedAddresses.find(element.label) != m_lockedAddresses.end()) continue;

            if (m_candidateAddresses.find(element.label) == m_candidateAddresses.end()) {
                lock.unlock();
                auto found = m_memory.ScanForValue<int>(element.value, "RAM search [" + element.label + "]");
                lock.lock();
                m_candidateAddresses[element.label] = found;
                m_lastSeenValue[element.label] = element.value;
                if (!found.empty()) {
                    aio::state.AddLog("Auto candidates [" + element.label + "]: " + std::to_string(found.size()));
                }
            } else if (m_candidateAddresses[element.label].size() > 1 &&
                       element.value != m_lastSeenValue[element.label]) {
                lock.unlock();
                auto refined = m_memory.RefineScan<int>(m_candidateAddresses[element.label], element.value);
                lock.lock();

                m_candidateAddresses[element.label] = refined;
                m_lastSeenValue[element.label] = element.value;

                if (m_candidateAddresses[element.label].size() == 1) {
                    Address lockedAddr = m_candidateAddresses[element.label][0];
                    m_lockedAddresses[element.label] = lockedAddr;
                    aio::state.SetCheatLocked(element.label, true);

                    auto [modName, offset] = m_memory.GetModuleRelativeOffset(lockedAddr);
                    aio::state.RegisterFoundCheatInt(element.label, offset, element.value);

                    std::unordered_map<std::string, OffsetInfo> saveData;
                    saveData[element.label] = {"", offset, element.label};
                    std::strncpy(saveData[element.label].moduleName, modName.c_str(),
                                 sizeof(saveData[element.label].moduleName) - 1);
                    saveData[element.label].moduleName[sizeof(saveData[element.label].moduleName) - 1] = '\0';
                    DatabaseManager::SaveOffsets(aio::state.targetName, saveData);
                    aio::state.AddLog("Lock success: [" + element.label + "] saved as module offset.");
                    m_aiRequestPending = true;
                }
            }
        }

        auto now = std::chrono::steady_clock::now();
        if (now - m_lastAIRequest >= AI_REQUEST_INTERVAL) {
            m_aiRequestPending = true;
        }

        if (m_aiRequestPending && !m_aiBusy) {
            m_aiRequestPending = false;
            RunAISuggestionTask();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

void LogicHub::CollectValueStatistics() {}

std::vector<std::string> LogicHub::GetAISuggestions() const {
    std::lock_guard<std::mutex> lock(m_aiMutex);
    return m_aiSuggestions;
}

} // namespace aio
