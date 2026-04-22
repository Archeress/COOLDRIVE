#include "OverlayManager.hpp"
#include "logic/LogicHub.hpp"
#include <iostream>
#include <string>
#include <algorithm>
#include <cstring>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace aio {

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
#endif

namespace {
constexpr float kOverlayClearColor[4] = {0.02f, 0.03f, 0.05f, 1.0f};
constexpr DWORD kSafeWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
constexpr DWORD kSafeWindowExStyle = WS_EX_APPWINDOW;
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_KEYMENU) return 0;
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

OverlayManager::OverlayManager(GlobalState& state, LogicHub& logicHub)
    : m_state(state), m_logicHub(logicHub) {}

OverlayManager::~OverlayManager() {
    m_watchdogRunning = false;
    if (m_watchdogThread.joinable()) {
        m_watchdogThread.join();
    }

    if (ImGui::GetCurrentContext()) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }

    if (m_pMainRenderTargetView) m_pMainRenderTargetView->Release();
    if (m_pSwapChain) m_pSwapChain->Release();
    if (m_pd3dDeviceContext) m_pd3dDeviceContext->Release();
    if (m_pd3dDevice) m_pd3dDevice->Release();

    if (m_hwnd) DestroyWindow(m_hwnd);
    UnregisterClass("COOLDRIVE_Premium_Overlay", GetModuleHandle(NULL));
}

void OverlayManager::Initialize(HWND target) {
    m_targetWindow = target;

    WNDCLASSEX wc = {sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(NULL),
                     NULL, NULL, NULL, NULL, "COOLDRIVE_Premium_Overlay", NULL};
    RegisterClassEx(&wc);

    RECT wr = {0, 0, kSafeWidth, kSafeHeight};
    AdjustWindowRectEx(&wr, kSafeWindowStyle, FALSE, kSafeWindowExStyle);
    const int outerW = wr.right - wr.left;
    const int outerH = wr.bottom - wr.top;

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    const int startX = (sw - outerW) / 2;
    const int startY = (sh - outerH) / 2;

    m_hwnd = CreateWindowEx(kSafeWindowExStyle,
                            wc.lpszClassName, "COOLDRIVE AI - PREMIUM KONTROLLZENTRUM", kSafeWindowStyle,
                            startX, startY, outerW, outerH, NULL, NULL, wc.hInstance, NULL);

    if (!m_hwnd) {
        std::cerr << "[Overlay] [CRITICAL] Window Creation Failed!" << std::endl;
        return;
    }
    SetWindowPos(m_hwnd, HWND_NOTOPMOST, startX, startY, outerW, outerH, 0);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    D3D_FEATURE_LEVEL featureLevel;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0,
                                                D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice,
                                                &featureLevel, &m_pd3dDeviceContext);
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0,
                                           D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice,
                                           &featureLevel, &m_pd3dDeviceContext);
    }

    if (FAILED(hr)) {
        std::cerr << "[Overlay] [CRITICAL] D3D11 Failure!" << std::endl;
        return;
    }

    ID3D11Texture2D* backBuffer = nullptr;
    hr = m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (SUCCEEDED(hr) && backBuffer) {
        m_pd3dDevice->CreateRenderTargetView(backBuffer, NULL, &m_pMainRenderTargetView);
        backBuffer->Release();
    }

    ShowWindow(m_hwnd, SW_SHOWNORMAL);
    UpdateWindow(m_hwnd);

    aio::state.AddLog("SICHERHEITS-KONTROLLFENSTER aktiv. Kein In-Game Overlay erforderlich.");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    SetupPremiumStyle();
    ImGui_ImplWin32_Init(m_hwnd);
    ImGui_ImplDX11_Init(m_pd3dDevice, m_pd3dDeviceContext);

    m_lastFrameTickMs.store(GetTickCount64());
    m_watchdogRunning = true;
    m_watchdogThread = std::thread([this]() {
        constexpr ULONGLONG kStallThresholdMs = 2000;
        while (m_watchdogRunning.load()) {
            Sleep(250);
            if (!m_hwnd) continue;

            const ULONGLONG lastTick = m_lastFrameTickMs.load();
            if (lastTick == 0) continue;
            const ULONGLONG now = GetTickCount64();
            if (now <= lastTick + kStallThresholdMs) continue;

            if (!m_watchdogForcedHidden.exchange(true)) {
                SetWindowPos(m_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE);
                ShowWindow(m_hwnd, SW_HIDE);
                m_state.AddLog("Sicherheits-Watchdog: Render-Stall erkannt, Overlay wurde ausgeblendet.");
            }
        }
    });
}

void OverlayManager::SetupPremiumStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(15, 15);
    style.WindowRounding = 10.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.GrabRounding = 12.0f;
    style.ScrollbarRounding = 12.0f;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.SeparatorTextPadding = ImVec2(20.0f, 10.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.01f, 0.02f, 0.03f, 0.94f);
    c[ImGuiCol_Border] = ImVec4(0.00f, 0.60f, 0.85f, 0.40f);
    c[ImGuiCol_TitleBg] = ImVec4(0.01f, 0.05f, 0.10f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.02f, 0.12f, 0.25f, 1.00f);
    c[ImGuiCol_Tab] = ImVec4(0.03f, 0.08f, 0.15f, 0.90f);
    c[ImGuiCol_TabActive] = ImVec4(0.00f, 0.45f, 0.75f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.00f, 0.55f, 0.85f, 0.95f);
    c[ImGuiCol_Button] = ImVec4(0.05f, 0.20f, 0.40f, 0.80f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.00f, 0.45f, 0.75f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.00f, 0.55f, 0.95f, 1.00f);
    c[ImGuiCol_FrameBg] = ImVec4(0.04f, 0.06f, 0.10f, 0.90f);
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.95f, 1.00f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.00f, 0.85f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.00f, 0.45f, 0.75f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.00f, 0.65f, 1.00f, 1.00f);
}

void OverlayManager::Render() {
    if (!m_hwnd || !m_pd3dDeviceContext || !m_pMainRenderTargetView) return;
    m_lastFrameTickMs.store(GetTickCount64());

    // Emergency app shutdown: Ctrl+Shift+End
    if ((GetAsyncKeyState(VK_END) & 1) &&
        (GetAsyncKeyState(VK_CONTROL) & 0x8000) &&
        (GetAsyncKeyState(VK_SHIFT) & 0x8000)) {
        ShowWindow(m_hwnd, SW_HIDE);
        m_state.AddLog("Notabschaltung angefordert (Strg+Umschalt+Ende).");
        m_state.isRunning = false;
        return;
    }

    MSG msg;
    while (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (msg.message == WM_QUIT) return;
    }

    if (m_watchdogForcedHidden.load()) {
        if (GetAsyncKeyState(VK_END) & 1) {
            m_watchdogForcedHidden = false;
            m_panicHidden = false;
            ShowWindow(m_hwnd, SW_SHOWNORMAL);
            m_state.AddLog("Sicherheits-Watchdog durch Benutzer zurückgesetzt.");
        } else {
            return;
        }
    }

    if (GetAsyncKeyState(VK_END) & 1) {
        m_panicHidden = !m_panicHidden;
        if (m_panicHidden) {
            ShowWindow(m_hwnd, SW_HIDE);
            m_state.AddLog("Overlay-Panikmodus AN (versteckt). Drücke [Ende] zum Zeigen.");
        } else {
            ShowWindow(m_hwnd, SW_SHOWNORMAL);
            m_state.AddLog("Overlay-Panikmodus AUS.");
        }
    }
    if (m_panicHidden) return;

    UpdateOverlayPosition();
    SetWindowPos(m_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    ApplyInteractivityFlags();

    if (m_isMinimized) {
        DrawCompactPanel();
    } else {
        DrawTrainerUI();
        DrawVisualDebugger();
    }

    ImGui::Render();
    m_pd3dDeviceContext->OMSetRenderTargets(1, &m_pMainRenderTargetView, NULL);
    m_pd3dDeviceContext->ClearRenderTargetView(m_pMainRenderTargetView, kOverlayClearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    m_pSwapChain->Present(1, 0);
}

void OverlayManager::UpdateOverlayPosition() {
    RECT client{};
    if (!GetClientRect(m_hwnd, &client)) return;

    const int clientW = client.right - client.left;
    const int clientH = client.bottom - client.top;
    if (clientW <= 0 || clientH <= 0) return;

    if (width != clientW || height != clientH) {
        width = clientW;
        height = clientH;
        ResizeSwapChain(static_cast<UINT>(clientW), static_cast<UINT>(clientH));
    }
    m_state.overlayPos = {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)};
}

void OverlayManager::MoveToSafeFloatingWindow() {
    RECT wr = {0, 0, kSafeWidth, kSafeHeight};
    AdjustWindowRectEx(&wr, kSafeWindowStyle, FALSE, kSafeWindowExStyle);
    const int outerW = wr.right - wr.left;
    const int outerH = wr.bottom - wr.top;

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    const int x = (sw - outerW) / 2;
    const int y = (sh - outerH) / 2;
    SetWindowPos(m_hwnd, HWND_NOTOPMOST, x, y, outerW, outerH, SWP_SHOWWINDOW);

    if (width != kSafeWidth || height != kSafeHeight || posX != x || posY != y) {
        width = kSafeWidth;
        height = kSafeHeight;
        posX = x;
        posY = y;
        ResizeSwapChain(static_cast<UINT>(kSafeWidth), static_cast<UINT>(kSafeHeight));
    }
}

void OverlayManager::ApplyInteractivityFlags() {
    (void)m_clickThrough;
}

void OverlayManager::DrawTrainerUI() {
    ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
    const float maxPanelHeight = ImGui::GetIO().DisplaySize.y - 28.0f;
    const float displayHeight = ImGui::GetIO().DisplaySize.y - 28.0f;
    const float panelHeight = (std::clamp)(displayHeight, 120.0f, maxPanelHeight);
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x - 28.0f, panelHeight), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(m_panelAlpha);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove;
    ImGui::Begin("COOLDRIVE - PREMIUM LEITSTELLE", nullptr, flags);

    ImGui::Text("Zielprozess: %s", m_state.targetName[0] ? m_state.targetName : "Warte auf Spiel...");
    ImGui::Text("Aufgabe: %s", m_state.GetScanTask().c_str());
    ImGui::ProgressBar(m_state.scanProgress, ImVec2(-1, 8), "");
    ImGui::Spacing();

    if (ImGui::BeginTabBar("CoreTabs")) {
        if (ImGui::BeginTabItem("MODS")) {
            auto database = m_state.GetDatabaseCache();
            if (database.empty()) {
                ImGui::TextDisabled("Keine aktiven Adressen gefunden.");
            } else {
                ImGui::BeginChild("CheatChild", ImVec2(0, 180), true);
                for (const auto& [name, info] : database) {
                    bool active = m_state.IsInfiniteActive(name);
                    if (ImGui::Checkbox(name.c_str(), &active)) {
                        m_logicHub.ToggleInfinite(name, active);
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("0x%X", static_cast<unsigned int>(info.offset));
                }
                ImGui::EndChild();
            }
            if (ImGui::Button("KI-ANALYSE AKTUALISIEREN", ImVec2(-1, 35))) {
                m_logicHub.RequestAISuggestions(true);
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("SCHNITTSTELLE")) {
            auto hud = m_state.GetVisibleHUD();
            ImGui::BeginChild("HUDLive", ImVec2(0, 205), true);
            if (hud.empty()) {
                ImGui::TextDisabled("Keine visuellen Signale erkannt.");
            } else {
                for (const auto& el : hud) {
                    ImGui::Text("%s: %d (%.2f)", el.label.c_str(), el.value, el.confidence);
                    ImGui::SameLine();
                    std::string btn = "Mapping##" + el.label;
                    if (ImGui::Button(btn.c_str())) m_logicHub.StartMapping(el.label);
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("Alle sichtbaren Signale mappen", ImVec2(-1, 30))) {
                for (const auto& el : hud) m_logicHub.StartMapping(el.label);
            }

            static const std::array<const char*, 5> labels = {"Health", "Stamina", "Mana", "Ammo", "Gold"};
            auto defaultProfileFor = [](const std::string& name) {
                VisionProfile p{};
                if (name == "Ammo") return VisionProfile{0.72f, 0.82f, 0.27f, 0.17f, true, false};
                if (name == "Gold") return VisionProfile{0.66f, 0.01f, 0.32f, 0.13f, true, true};
                if (name == "Health") return VisionProfile{0.02f, 0.04f, 0.36f, 0.09f, false, false};
                if (name == "Stamina") return VisionProfile{0.02f, 0.13f, 0.36f, 0.09f, false, false};
                if (name == "Mana") return VisionProfile{0.02f, 0.22f, 0.36f, 0.09f, false, false};
                return p;
            };
            auto profiles = m_logicHub.GetVisionCalibrations();
            const std::string selected = labels[static_cast<size_t>(m_calibSelection)];
            if (!m_editLoaded) {
                if (auto it = profiles.find(selected); it != profiles.end()) {
                    m_editProfile = it->second;
                } else {
                    m_editProfile = defaultProfileFor(selected);
                }
                m_editLoaded = true;
            }

            ImGui::Separator();
            ImGui::Text("Kalibrierung pro Spiel");
            int prevSelection = m_calibSelection;
            ImGui::Combo("Signal", &m_calibSelection, labels.data(), static_cast<int>(labels.size()));
            if (prevSelection != m_calibSelection) {
                m_editLoaded = false;
            }
            ImGui::SliderFloat("ROI X", &m_editProfile.x, 0.0f, 0.95f, "%.3f");
            ImGui::SliderFloat("ROI Y", &m_editProfile.y, 0.0f, 0.95f, "%.3f");
            ImGui::SliderFloat("ROI W", &m_editProfile.w, 0.02f, 1.0f, "%.3f");
            ImGui::SliderFloat("ROI H", &m_editProfile.h, 0.02f, 1.0f, "%.3f");
            ImGui::Checkbox("Numerisches OCR", &m_editProfile.numeric);
            ImGui::Checkbox("Gelben Text bevorzugen", &m_editProfile.preferYellow);
            if (ImGui::Button("Kalibrierung anwenden", ImVec2(-1, 28))) {
                m_logicHub.SetVisionCalibration(selected, m_editProfile, false);
                m_state.AddLog("Kalibrierung angewendet: " + selected);
            }
            if (ImGui::Button("Für dieses Spiel speichern", ImVec2(-1, 28))) {
                m_logicHub.SetVisionCalibration(selected, m_editProfile, true);
                m_state.AddLog("Kalibrierung dauerhaft gespeichert: " + selected);
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("K.I. ANALYSE")) {
            auto suggestions = m_logicHub.GetAISuggestions();
            ImGui::BeginChild("AIScroll", ImVec2(0, 205), true);
            if (suggestions.empty()) {
                ImGui::TextDisabled("Keine KI-Analysen verfügbar.");
            } else {
                for (const auto& line : suggestions) {
                    ImGui::TextWrapped("%s", line.c_str());
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("KI-Scan erzwingen", ImVec2(-1, 30))) {
                m_logicHub.RequestAISuggestions(true);
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("PROTOKOLL")) {
            auto logs = m_state.GetLogsCache();
            ImGui::BeginChild("LogChild", ImVec2(0, 238), true);
            for (const auto& line : logs) ImGui::TextWrapped("%s", line.c_str());
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::TextDisabled("Optionen");
    ImGui::SliderFloat("Transparenz", &m_panelAlpha, 0.22f, 1.0f, "%.2f");
    ImGui::Checkbox("Fadenkreuz anzeigen", &m_showReticle);

    ImGui::Spacing();
    if (ImGui::Button("Minimieren", ImVec2(120, 32))) m_isMinimized = true;
    ImGui::SameLine();
    if (ImGui::Button("Beenden", ImVec2(120, 32))) m_state.isRunning = false;
    ImGui::End();
}

void OverlayManager::DrawCompactPanel() {
    ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(240, 78), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha((std::clamp)(m_panelAlpha - 0.10f, 0.18f, 0.80f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    ImGui::Begin("compact_panel", nullptr, flags);
    if (ImGui::Button("Öffnen", ImVec2(70, 28))) m_isMinimized = false;
    ImGui::SameLine();
    ImGui::Text("Scan %d%%", static_cast<int>(m_state.scanProgress * 100.0f));
    ImGui::TextDisabled("%s", m_state.GetScanTask().c_str());
    ImGui::End();
}

void OverlayManager::DrawVisualDebugger() {
    if (!m_showReticle) return;
    if (m_state.overlayPos.z <= 0 || m_state.overlayPos.w <= 0) return;

    auto dl = ImGui::GetBackgroundDrawList();
    ImVec2 center(m_state.overlayPos.z * 0.5f, m_state.overlayPos.w * 0.5f);
    dl->AddCircle(center, 22.0f, IM_COL32(120, 220, 255, 120), 36, 1.4f);
    dl->AddLine(ImVec2(center.x - 12, center.y), ImVec2(center.x + 12, center.y), IM_COL32(120, 220, 255, 120), 1.2f);
    dl->AddLine(ImVec2(center.x, center.y - 12), ImVec2(center.x, center.y + 12), IM_COL32(120, 220, 255, 120), 1.2f);
}

void OverlayManager::ResizeSwapChain(UINT newWidth, UINT newHeight) {
    if (!m_pSwapChain || !m_pd3dDevice || !m_pd3dDeviceContext) return;
    if (newWidth == 0 || newHeight == 0) return;

    if (m_pMainRenderTargetView) {
        m_pMainRenderTargetView->Release();
        m_pMainRenderTargetView = nullptr;
    }

    m_pd3dDeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
    HRESULT hr = m_pSwapChain->ResizeBuffers(0, newWidth, newHeight, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) {
        m_state.AddLog("Overlay: swapchain resize failed.");
        return;
    }

    ID3D11Texture2D* backBuffer = nullptr;
    hr = m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(hr) || !backBuffer) {
        m_state.AddLog("Overlay: no backbuffer after resize.");
        return;
    }

    hr = m_pd3dDevice->CreateRenderTargetView(backBuffer, nullptr, &m_pMainRenderTargetView);
    backBuffer->Release();
    if (FAILED(hr)) m_state.AddLog("Overlay: failed to recreate render target.");
}

#ifdef __clang__
#pragma clang diagnostic pop
#endif

} // namespace aio
