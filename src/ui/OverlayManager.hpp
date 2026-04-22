#pragma once
#include <windows.h>
#include <d3d11.h>
#include "../../include/Common.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <array>
#include <thread>
#include <atomic>

namespace aio {

    // Vorwärtsdeklaration
    class LogicHub;

    /**
     * @brief Manager für das Premium-Glas-Overlay und die UI-Interaktionen.
     */
    class OverlayManager {
    public:
        explicit OverlayManager(GlobalState& state, LogicHub& logicHub);
        ~OverlayManager();

        void Initialize(HWND target);
        void Render();
        void SetupPremiumStyle();

    private:
        static constexpr int kSafeWidth = 420;
        static constexpr int kSafeHeight = 620;

        void UpdateOverlayPosition();
        void MoveToSafeFloatingWindow();
        void ApplyInteractivityFlags();
        void DrawTrainerUI();
        void DrawCompactPanel();
        void DrawVisualDebugger();
        void ResizeSwapChain(UINT width, UINT height);

        GlobalState& m_state;
        LogicHub& m_logicHub; // Referenz zum LogicHub für KI-Vorschläge
        HWND m_hwnd = nullptr;
        HWND m_targetWindow = nullptr;
        bool m_isMinimized = true;
        bool m_clickThrough = false;
        bool m_panicHidden = false;
        bool m_showReticle = false;
        float m_panelAlpha = 0.58f;
        int m_calibSelection = 0;
        VisionProfile m_editProfile{};
        bool m_editLoaded = false;

        // Window dimensions for optimization
        int width = 0;
        int height = 0;
        int posX = 0;
        int posY = 0;

        // D3D11 Ressourcen
        ID3D11Device* m_pd3dDevice = nullptr;
        ID3D11DeviceContext* m_pd3dDeviceContext = nullptr;
        IDXGISwapChain* m_pSwapChain = nullptr;
        ID3D11RenderTargetView* m_pMainRenderTargetView = nullptr;

        // Safety watchdog: hide overlay if render heartbeat stalls.
        std::thread m_watchdogThread;
        std::atomic<bool> m_watchdogRunning{false};
        std::atomic<bool> m_watchdogForcedHidden{false};
        std::atomic<ULONGLONG> m_lastFrameTickMs{0};
    };

}
