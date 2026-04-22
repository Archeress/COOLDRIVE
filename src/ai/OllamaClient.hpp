#pragma once

#include <string>
#include <vector>
#include <windows.h>
#include <winhttp.h>

namespace aio {

class OllamaClient {
public:
    OllamaClient(const std::string& baseUrl = "http://localhost:11434");
    ~OllamaClient();

    bool IsAvailable() const;

    /**
     * @brief Fragt das Ollama-Modell nach einer Analyse von Speicherwerten an
     * @param values Die gefundenen Speicherwerte und ihre Häufigkeiten
     * @param context Zusatzkontext (Spielname, aktueller HUD-Wert etc.)
     * @return Vorschläge für interessante Cheat-Kandidaten oder leere Vektor bei Fehler
     */
    std::vector<std::string> GetCheatSuggestions(
        const std::vector<std::pair<int, int>>& valueFrequency,
        const std::string& context = "");

private:
    std::string m_baseUrl;
    bool m_available = false;
    HINTERNET m_session = nullptr;
    HINTERNET m_connection = nullptr;
    bool m_useTls = false;

    bool InitializeWinHttp();
    std::string SendRequest(const std::string& endpoint, const std::string& jsonPayload);
    void CleanupWinHttp();
};

} // namespace aio
