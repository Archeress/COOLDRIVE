#include "OllamaClient.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

namespace aio {

namespace {
std::string JsonEscape(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 32);
    for (char c : input) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string ExtractJsonStringValue(const std::string& json, const std::string& key) {
    const std::string needle = "\"" + key + "\":\"";
    size_t start = json.find(needle);
    if (start == std::string::npos) return {};
    start += needle.size();

    std::string out;
    bool escaped = false;
    for (size_t i = start; i < json.size(); ++i) {
        char c = json[i];
        if (escaped) {
            switch (c) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                default: out.push_back(c); break;
            }
            escaped = false;
            continue;
        }
        if (c == '\\') {
            escaped = true;
            continue;
        }
        if (c == '"') {
            return out;
        }
        out.push_back(c);
    }
    return {};
}
} // namespace

OllamaClient::OllamaClient(const std::string& baseUrl)
    : m_baseUrl(baseUrl) {
    // Entferne trailing slash falls vorhanden
    if (!m_baseUrl.empty() && m_baseUrl.back() == '/') {
        m_baseUrl.pop_back();
    }
    m_available = InitializeWinHttp();
}

OllamaClient::~OllamaClient() {
    CleanupWinHttp();
}

bool OllamaClient::IsAvailable() const {
    return m_available;
}

bool OllamaClient::InitializeWinHttp() {
    // WinHTTP Session initialisieren
    m_session = WinHttpOpen(L"AutonomousAIO/1.0",
                           WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                           WINHTTP_NO_PROXY_NAME,
                           WINHTTP_NO_PROXY_BYPASS, 0);

    if (!m_session) {
        std::cerr << "[Ollama] Fehler beim Öffnen der WinHTTP Session: "
                  << GetLastError() << std::endl;
        return false;
    }

    // Zeitlimits setzen (wichtig für Ollama-Anfragen die länger dauern können)
    DWORD timeout = 30000; // 30 Sekunden Timeout
    WinHttpSetTimeouts(m_session, timeout, timeout, timeout, timeout);

    // Verbindung zum Server herstellen
    // Extrahiere Host und Port aus m_baseUrl (z.B. "http://localhost:11434")
    std::wstring host;
    INTERNET_PORT port = 80; // Standard HTTP Port

    size_t protocolEnd = m_baseUrl.find("://");
    if (protocolEnd != std::string::npos) {
        std::string scheme = m_baseUrl.substr(0, protocolEnd);
        std::transform(scheme.begin(), scheme.end(), scheme.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
        m_useTls = (scheme == "https");

        std::string urlWithoutProtocol = m_baseUrl.substr(protocolEnd + 3);
        size_t portPos = urlWithoutProtocol.find(":");
        if (portPos != std::string::npos) {
            host = std::wstring(urlWithoutProtocol.begin(),
                              urlWithoutProtocol.begin() + portPos);
            try {
                port = std::stoi(urlWithoutProtocol.substr(portPos + 1));
            } catch (...) {
                port = 80; // Fallback auf Standardport
            }
        } else {
            host = std::wstring(urlWithoutProtocol.begin(), urlWithoutProtocol.end());
            port = m_useTls ? 443 : 80;
        }
    } else {
        host = std::wstring(m_baseUrl.begin(), m_baseUrl.end());
        m_useTls = false;
    }

    m_connection = WinHttpConnect(m_session, host.c_str(), port, 0);
    if (!m_connection) {
        std::cerr << "[Ollama] Fehler beim Herstellen der Verbindung: "
                  << GetLastError() << std::endl;
        CleanupWinHttp();
        return false;
    }

    std::cerr << "[Ollama] WinHTTP Verbindung erfolgreich hergestellt zu "
              << m_baseUrl << std::endl;
    return true;
}

void OllamaClient::CleanupWinHttp() {
    if (m_connection) {
        WinHttpCloseHandle(m_connection);
        m_connection = nullptr;
    }
    if (m_session) {
        WinHttpCloseHandle(m_session);
        m_session = nullptr;
    }
}

std::string OllamaClient::SendRequest(const std::string& endpoint, const std::string& jsonPayload) {
    if (!m_session || !m_connection) {
        std::cerr << "[Ollama] Keine gültige WinHTTP Verbindung" << std::endl;
        return R"({"error": "Keine Verbindung zu Ollama"})";
    }

    std::wstring wEndpoint = std::wstring(endpoint.begin(), endpoint.end());
    HINTERNET request = WinHttpOpenRequest(m_connection, L"POST", wEndpoint.c_str(),
                                          NULL, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES,
                                          m_useTls ? WINHTTP_FLAG_SECURE : 0);

    if (!request) {
        std::cerr << "[Ollama] Fehler beim Öffnen der Anfrage: "
                  << GetLastError() << std::endl;
        return R"({"error": "Konnte Anfrage nicht öffnen"})";
    }

    // Header setzen
    LPCWSTR headers = L"Content-Type: application/json\r\n";
    BOOL result = WinHttpAddRequestHeaders(request, headers,
                                          -lstrlenW(headers),
                                          WINHTTP_ADDREQ_FLAG_ADD);

    if (!result) {
        std::cerr << "[Ollama] Fehler beim Hinzufügen der Header: "
                  << GetLastError() << std::endl;
        WinHttpCloseHandle(request);
        return R"({"error": "Konnte Header nicht setzen"})";
    }

    // Daten senden
    result = WinHttpSendRequest(request,
                               WINHTTP_NO_ADDITIONAL_HEADERS,
                               0,
                               (LPVOID)jsonPayload.c_str(),
                               (DWORD)jsonPayload.length(),
                               (DWORD)jsonPayload.length(),
                               0);

    if (!result) {
        std::cerr << "[Ollama] Fehler beim Senden der Anfrage: "
                  << GetLastError() << std::endl;
        WinHttpCloseHandle(request);
        return R"({"error": "Konnte Daten nicht senden"})";
    }

    // Empfangen der Antwort
    result = WinHttpReceiveResponse(request, NULL);
    if (!result) {
        std::cerr << "[Ollama] Fehler beim Empfangen der Antwort: "
                  << GetLastError() << std::endl;
        WinHttpCloseHandle(request);
        return R"({"error": "Konnte Antwort nicht empfangen"})";
    }

    // Antwort lesen
    std::string response;
    DWORD bytesRead = 0;
    char buffer[4096];

    do {
        result = WinHttpReadData(request, (LPVOID)buffer, sizeof(buffer)-1, &bytesRead);
        if (!result) {
            std::cerr << "[Ollama] Fehler beim Lesen der Antwort: "
                      << GetLastError() << std::endl;
            break;
        }

        if (bytesRead > 0) {
            buffer[bytesRead] = '\0'; // Null-terminieren
            response.append(buffer, bytesRead);
        }
    } while (bytesRead > 0);

    WinHttpCloseHandle(request);

    // Debug-Ausgabe (kann später entfernt werden)
    std::cerr << "[Ollama] Antwort erhalten (" << response.length() << " Bytes): "
              << response.substr(0, std::min<size_t>(200, response.length()))
              << (response.length() > 200 ? "..." : "") << std::endl;

    return response;
}

std::vector<std::string> OllamaClient::GetCheatSuggestions(
    const std::vector<std::pair<int, int>>& valueFrequency,
    const std::string& context) {

    if (!m_available) {
        return {"Ollama nicht verfügbar - Stelle sicher dass ollama.exe läuft"};
    }

    // Erstelle eine Zusammenfassung der gefundenen Werte für die KI
    std::stringstream summary;
    summary << "Gefundene Speicherwerte im Kontext: " << context << "\n";
    summary << "Top 20 häufigste Werte:\n";

    int count = 0;
    for (const auto& [value, freq] : valueFrequency) {
        if (count >= 20) break;
        summary << "  Wert " << value << ": tritt " << freq << "x auf\n";
        count++;
    }

    const std::string prompt =
        "Analyze these memory value frequencies from a game process and suggest likely cheat targets "
        "(health, ammo, money, stamina). Return concise actionable hints.\n" + summary.str();

    // Erstelle das JSON für die Ollama-Anfrage mit dem angegebenen Modell
    std::string jsonPayload =
        std::string("{\"model\":\"nemotron-3-super:cloud\",\"prompt\":\"") + JsonEscape(prompt) +
        "\",\"stream\":false,\"options\":{\"temperature\":0.5,\"top_p\":0.9}}";

    std::string response = SendRequest("/api/generate", jsonPayload);

    // Parse die Ollama-Antwort um die Vorschläge zu extrahieren
    std::vector<std::string> suggestions;

    try {
        std::string aiResponse = ExtractJsonStringValue(response, "response");
        if (!aiResponse.empty()) {
            std::stringstream ss(aiResponse);
            std::string line;
            while (std::getline(ss, line)) {
                if (!line.empty() && line.length() > 6) {
                    suggestions.push_back("AI: " + line);
                }
            }
            if (suggestions.empty()) {
                suggestions.push_back("AI: " + aiResponse.substr(0, 180) +
                                      (aiResponse.length() > 180 ? "..." : ""));
            }
        }
    } catch (...) {
        suggestions.push_back("AI raw response: " +
                             response.substr(0, 100) +
                             (response.length() > 100 ? "..." : ""));
    }

    // Fallback falls irgendwas schiefgeht
    if (suggestions.empty()) {
        suggestions = {
            "KI-Verbindung hergestellt aber keine verwertbaren Vorschläge erhalten",
            "Versuche es später erneut oder überprüfe die Ollama-Logs",
            "Aktuell verwendet Modell: nemotron-3-super:cloud"
        };
    }

    return suggestions;
}

} // namespace aio
