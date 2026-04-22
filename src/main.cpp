#include <iostream>
#include <memory>
#include <thread>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

#include "../include/Common.hpp"
#include "core/MemoryEngine.hpp"
#include "core/ProcessDetector.hpp"
#include "vision/VisualAgent.hpp"
#include "ui/OverlayManager.hpp"
#include "logic/LogicHub.hpp"
#include <libmem/libmem.hpp>

using namespace aio;

/**
 * @brief Hilfsfunktion um das Hauptfenster eines Prozesses zu finden.
 */
HWND FindMainWindow(DWORD process_id) {
    Params params = { process_id, NULL };

    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto p = (Params*)lParam;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == p->pid && GetWindow(hwnd, GW_OWNER) == NULL && IsWindowVisible(hwnd)) {
            p->hwnd = hwnd;
            return FALSE;
        }
        return TRUE;
    }, (LPARAM)&params);
    
    return params.hwnd;
}

int main() {
    std::cout << "Starting Autonomous AI Trainer (AIO) v1.1.0 Premium..." << std::endl;
    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::cout << "Executable: " << exePath << std::endl;
    aio::state.AddLog(std::string("Executable: ") + exePath);

    // Initialisierung der Experten-Module
    auto memory = std::make_unique<aio::MemoryEngine>();
    auto vision = std::make_unique<aio::VisualAgent>();
    auto logic   = std::make_unique<aio::LogicHub>(*memory, *vision);
    auto overlay = std::make_unique<OverlayManager>(aio::state, *logic);
    auto detector = std::make_unique<ProcessDetector>();

    // Premium-Vorbereitung: Debug-Rechte anfordern
    if (memory->EnforceDebugPrivilege()) {
        std::cout << "[Premium] Debug-Privilegien aktiviert." << std::endl;
        aio::state.AddLog("System: Debug-Privilegien aktiviert.");
    } else {
        std::cout << "[Warning] Keine Debug-Privilegien erhalten." << std::endl;
        aio::state.AddLog("System: Keine Debug-Privilegien.");
    }

    // Speicher-Referenz für Konsolenbefehle setzen
    aio::memoryEngine = memory.get();

    // Main Attachment Thread
    std::thread attachmentThread([&]() {
        while (aio::state.isRunning) {
            if (!aio::state.gameAttached) {
                if (auto foundPid = detector->FindActiveGame()) {
                    auto proc = libmem::GetProcess(*foundPid);
                    if (proc) {
                        aio::state.targetPid = *foundPid;
                        strncpy(aio::state.targetName, proc->name.c_str(), sizeof(aio::state.targetName));
                        strncpy(aio::state.targetPath, proc->path.c_str(), sizeof(aio::state.targetPath));
                        aio::state.targetWindow = FindMainWindow(*foundPid);

                        // Öffne Prozess mit hohen Rechten
                        HANDLE hProc = memory->OpenGameProcess(proc->name);
                        if (hProc) {
                            aio::state.gameAttached = true;
                            aio::state.AddLog("Attached to: " + std::string(proc->name) + " (Full Access)");
                        } else {
                            memory->SetProcess(*proc);
                            aio::state.gameAttached = true;
                            aio::state.AddLog("Attached to: " + std::string(proc->name) + " (Limited Access)");
                        }
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    });

    // Main UI Loop
    try {
        overlay->Initialize(NULL);
        while (aio::state.isRunning) {
            overlay->Render();
            if (aio::state.gameAttached) {
                logic->Update();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    } catch (const std::exception& e) {
        std::cerr << "[CRITICAL] " << e.what() << std::endl;
        MessageBoxA(NULL, e.what(), "ERROR", MB_OK | MB_ICONERROR);
    }

    aio::state.isRunning = false;
    if (attachmentThread.joinable()) attachmentThread.join();

    return 0;
}
