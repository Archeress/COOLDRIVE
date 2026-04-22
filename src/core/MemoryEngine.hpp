#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Common.hpp"
#include <libmem/libmem.hpp>
#include <windows.h>
#include <tlhelp32.h>
#include <vector>
#include <string>
#include <optional>
#include <algorithm>
#include <thread>
#include <chrono>

namespace aio {

    /**
     * @brief Die "Memory Engine" ist das Herzstück für den direkten RAM-Zugriff.
     * Nutzt libmem und direkte Windows API Aufrufe für maximale Performance und Kontrolle.
     */
    class MemoryEngine {
    public:
        MemoryEngine() = default;
        ~MemoryEngine() {
            if (m_rawHandle && m_rawHandle != INVALID_HANDLE_VALUE) {
                CloseHandle(m_rawHandle);
            }
        }

        /**
         * @brief Fordert SE_DEBUG_NAME Rechte an, um Zugriff auf Systemprozesse zu erhalten.
         */
        bool EnforceDebugPrivilege() {
            HANDLE hToken;
            LUID luid;
            TOKEN_PRIVILEGES tp;

            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
                aio::state.AddLog("MemoryEngine: OpenProcessToken fehlgeschlagen");
                return false;
            }

            if (!LookupPrivilegeValue(NULL, SE_DEBUG_NAME, &luid)) {
                aio::state.AddLog("MemoryEngine: LookupPrivilegeValue fehlgeschlagen");
                CloseHandle(hToken);
                return false;
            }

            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

            if (!AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(TOKEN_PRIVILEGES), (PTOKEN_PRIVILEGES)NULL, (PDWORD)NULL)) {
                aio::state.AddLog("MemoryEngine: AdjustTokenPrivileges fehlgeschlagen");
                CloseHandle(hToken);
                return false;
            }

            if (GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
                aio::state.AddLog("MemoryEngine: Token Rechte konnten nicht vollständig zugewiesen werden");
                CloseHandle(hToken);
                return false;
            }

            CloseHandle(hToken);
            return true;
        }

        /**
         * @brief Findet einen Prozess per Name und gibt sein Handle zurück.
         */
        HANDLE OpenGameProcess(const std::string& processName) {
            PROCESSENTRY32 pe32;
            pe32.dwSize = sizeof(PROCESSENTRY32);

            HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (hSnapshot == INVALID_HANDLE_VALUE) return nullptr;

            DWORD pid = 0;
            if (Process32First(hSnapshot, &pe32)) {
                do {
                    std::string currentName = pe32.szExeFile;
                    if (currentName == processName) {
                        pid = pe32.th32ProcessID;
                        break;
                    }
                } while (Process32Next(hSnapshot, &pe32));
            }
            CloseHandle(hSnapshot);

            if (pid != 0) {
                m_rawHandle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
                if (m_rawHandle) {
                    auto proc = libmem::GetProcess(pid);
                    if (proc) m_process = proc;
                    return m_rawHandle;
                }
            }
            return nullptr;
        }

        /**
         * @brief Scannt den Arbeitsspeicher nach einem Initialwert (First Scan).
         */
        template <typename T>
        std::vector<Address> InitialScan(T value, const std::string& taskLabel = "Erster Scan...") {
            std::vector<Address> results;
            if (!m_rawHandle) return results;

            aio::state.SetScanTask(taskLabel);
            MEMORY_BASIC_INFORMATION mbi;
            unsigned char* addr = nullptr;

            // Speicherkartierung (Memory Mapping)
            while (VirtualQueryEx(m_rawHandle, addr, &mbi, sizeof(mbi))) {
                // Filtern nach committed, les- und schreibbaren Seiten
                if (mbi.State == MEM_COMMIT && 
                    ((mbi.Protect & PAGE_READWRITE) || (mbi.Protect & PAGE_EXECUTE_READWRITE)) &&
                    !(mbi.Protect & PAGE_GUARD)) 
                {
                    const size_t CHUNK_SIZE = 4096; // 4KB Chunks für Präzision
                    std::vector<unsigned char> buffer(CHUNK_SIZE + sizeof(T));
                    size_t offset = 0;

                    while (offset < mbi.RegionSize) {
                        size_t bytesToRead = (std::min)(CHUNK_SIZE, (size_t)mbi.RegionSize - offset);
                        SIZE_T bytesRead;

                        if (ReadProcessMemory(m_rawHandle, (unsigned char*)mbi.BaseAddress + offset, buffer.data(), bytesToRead, &bytesRead)) {
                            for (size_t i = 0; i <= bytesRead - sizeof(T); i++) {
                                T foundValue;
                                memcpy(&foundValue, &buffer[i], sizeof(T));
                                if (foundValue == value) {
                                    results.push_back((Address)mbi.BaseAddress + offset + i);
                                }
                            }
                        }
                        offset += bytesToRead;
                        if (!aio::state.isRunning) break;
                    }
                }
                addr += mbi.RegionSize;
                if (!aio::state.isRunning) break;
            }

            aio::state.SetScanTask("IDLE");
            return results;
        }

        /**
         * @brief Filtert die Adressen aus dem vorherigen Scan (Next Scan).
         */
        template <typename T>
        std::vector<Address> NextScan(const std::vector<Address>& candidates, T value) {
            std::vector<Address> refined;
            if (!m_rawHandle) return refined;

            for (Address addr : candidates) {
                T currentVal;
                SIZE_T bytesRead;
                if (ReadProcessMemory(m_rawHandle, (LPCVOID)addr, &currentVal, sizeof(T), &bytesRead)) {
                    if (currentVal == value) {
                        refined.push_back(addr);
                    }
                }
                if (!aio::state.isRunning) break;
            }
            return refined;
        }

        /**
         * @brief Schreibt einen Wert an eine Adresse (Manipulation).
         */
        template <typename T>
        bool PatchValue(Address address, T value) {
            if (!m_rawHandle) return false;
            SIZE_T bytesWritten;
            return WriteProcessMemory(m_rawHandle, (LPVOID)address, &value, sizeof(T), &bytesWritten);
        }

        /**
         * @brief Hält einen Wert dauerhaft stabil (Freeze).
         */
        template <typename T>
        void FreezeValue(Address address, T value, std::atomic<bool>& active) {
            std::thread([this, address, value, &active]() {
                while (active && aio::state.isRunning) {
                    PatchValue<T>(address, value);
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            }).detach();
        }

        // --- Abwärtskompatibilität zu libmem-Methoden ---
        
        template <typename T>
        std::vector<Address> ScanForValue(T value, const std::string& taskLabel = "Scanning...") {
            return InitialScan<T>(value, taskLabel);
        }

        template <typename T>
        std::vector<Address> RefineScan(const std::vector<Address>& previousAddresses, T newValue) {
            return NextScan<T>(previousAddresses, newValue);
        }

        std::optional<Address> FindSignature(const std::string& signature, const std::string& moduleName = "");

        std::pair<std::string, Address> GetModuleRelativeOffset(Address absoluteAddr);

        template <typename T>
        bool Write(Address address, T value) {
            return PatchValue<T>(address, value);
        }

        void SetProcess(const libmem::Process& process) { 
            m_process = process; 
            if (m_rawHandle && m_rawHandle != INVALID_HANDLE_VALUE) CloseHandle(m_rawHandle);
            m_rawHandle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, process.pid);
        }

        libmem::Process* GetProcess() {
            return m_process ? &(*m_process) : nullptr;
        }

    private:
        std::optional<libmem::Process> m_process;
        HANDLE m_rawHandle = nullptr;
    };

}
