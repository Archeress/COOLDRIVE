#include "ProcessDetector.hpp"
#include <libmem/libmem.hpp>
#include <windows.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>

namespace aio {

    /**
     * @brief Sucht nach einem aktiven Spielprozess.
     * @author @senior-architect @performance-engineer
     */
    std::optional<ProcessID> ProcessDetector::FindActiveGame() {
        auto processes = libmem::EnumProcesses();
        if (processes) {
            // PRIORITÄT 1: Explizite Spielnamen (wie StarRupture) im gesamten System suchen
            for (const auto& proc : *processes) {
                if (proc.pid == GetCurrentProcessId()) continue;
                if (IsBlacklisted(proc.name)) continue;

                std::string pName = proc.name;
                std::transform(pName.begin(), pName.end(), pName.begin(), [](unsigned char c){ return std::toupper(c); });
                
                if (pName.find("STARRUPTURE") != std::string::npos || 
                    pName.find("SHIPPING") != std::string::npos ||
                    pName.find("ELDEN") != std::string::npos ||
                    pName.find("UE5") != std::string::npos) {
                    aio::state.AddLog("Auton-Engine: Match found in process list: " + pName);
                    return static_cast<ProcessID>(proc.pid);
                }
            }
        }
        
        static int lastLogCount = 0;
        if (lastLogCount++ % 60 == 0) aio::state.AddLog("Auton-Radar: Scanning for active UE5/Game Engine...");

        // PRIORITÄT 2: Aktives Fenster (für unbekannte Spiele)
        HWND hwnd = GetForegroundWindow();
        if (hwnd) {
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid != 0 && pid != GetCurrentProcessId()) {
                if (HasGameSignature(pid)) return static_cast<ProcessID>(pid);
            }
        }

        // PRIORITÄT 3: Heuristik-Scan für alle Prozesse
        if (processes) {
            for (const auto& proc : *processes) {
                if (proc.pid == GetCurrentProcessId()) continue;
                if (IsBlacklisted(proc.name)) continue;
                if (HasGameSignature(proc.pid)) return static_cast<ProcessID>(proc.pid);
            }
        }

        return std::nullopt;
    }

    /**
     * @brief Sucht nach typischen Game-Engine-DLLs im Prozessspeicher.
     */
    bool ProcessDetector::HasGameSignature(ProcessID pid) {
        auto process = libmem::GetProcess(pid);
        if (!process) return false;

        // Blacklist-Check VORAB
        if (IsBlacklisted(process->name)) return false;

        auto modulesOpt = libmem::EnumModules(&(*process));
        if (!modulesOpt) return false;
        
        const auto& modules = *modulesOpt;

        // Erweiterte Signatur-Liste (UE5, Steam, DX)
        static const std::vector<std::string> gameSignatures = {
            "unityplayer", "mono-2.0", "unreal", "physx", "steam_api",
            "d3d11", "d3d12", "dxgi", "vulkan-1",
            "rendercore", "rhi", "engine", "slaterhirenderer", // UE5 Internals
            "galaxy64", "socialclub", "uplay_r1"
        };

        for (const auto& mod : modules) {
            std::string modName = mod.name;
            std::transform(modName.begin(), modName.end(), modName.begin(), [](unsigned char c){ return std::tolower(c); });

            for (const auto& sig : gameSignatures) {
                if (modName.find(sig) != std::string::npos) {
                    return true; 
                }
            }
        }
        
        return false; 
    }

    /**
     * @brief Filtert Windows-Systemprozesse aus.
     */
    bool ProcessDetector::IsBlacklisted(const std::string& processName) {
        std::string name = processName;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){ return std::toupper(c); });

        static const std::vector<std::string> blacklist = {
            "EXPLORER.EXE", "CHROME.EXE", "BRAVE.EXE", "MSEDGE.EXE", "FIREFOX.EXE",
            "WINDOWSTERMINAL.EXE", "PWSH.EXE", "POWERSHELL.EXE", "CMD.EXE", "CONHOST.EXE",
            "TASKMGR.EXE", "SYSTEMSETTINGS.EXE", "SEARCHHOST.EXE", "AUTONOMOUSAIO.EXE",
            "VMWARE", "VIRTUALBOX", "DISCORD.EXE", "STEAM.EXE", "ORIGIN.EXE", "VALORANT",
            "ANTIGRAVITY", "NVSPCAPS64.EXE", "NVIDIA SHARE.EXE", "NVCONTAINER.EXE", "NVDISPLAY.CONTAINER.EXE"
        };

        for (const auto& entry : blacklist) {
            if (name.find(entry) != std::string::npos) return true;
        }
        return false;
    }

}
