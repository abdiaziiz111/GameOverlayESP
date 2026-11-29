#pragma once

// ============================================================
//  Overlay.h
//  Transparent, borderless, click-through, always-on-top Win32
//  window backed by DirectX 11 + Dear ImGui.
//
//  Public API:
//      RunOverlay(void(*drawCallback)())   – blocking render loop
//      DrawLine(start, end, color, thickness)
// ============================================================

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dxgi.lib")

// ImGui headers  (relative to GameOverlayESP/ source directory)
#include "../imgui/imgui.h"
#include "../imgui/backends/imgui_impl_win32.h"
#include "../imgui/backends/imgui_impl_dx11.h"

#include <cstdint>
#include <stdexcept>
#include <string>

// ============================================================
//  Basic math types
// ============================================================
struct Vector2 { float x = 0.f, y = 0.f; };
struct Vector3 { float x = 0.f, y = 0.f, z = 0.f; };

struct view_matrix_t
{
    float matrix[4][4]{};
    float operator()(int row, int col) const noexcept { return matrix[row][col]; }
};

// ============================================================
//  Common colour constants
// ============================================================
namespace Colors
{
    constexpr ImColor Red    { 255,   0,   0, 255 };
    constexpr ImColor Green  {   0, 255,   0, 255 };
    constexpr ImColor Blue   {   0,   0, 255, 255 };
    constexpr ImColor White  { 255, 255, 255, 255 };
    constexpr ImColor Yellow { 255, 255,   0, 255 };
    constexpr ImColor Cyan   {   0, 255, 255, 255 };
}

// ============================================================
//  Screen dimensions
// ============================================================
constexpr int screenWidth  = 1920;
constexpr int screenHeight = 1080;

// ============================================================
//  Forward declaration required by imgui_impl_win32.cpp
// ============================================================
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd,
                                                              UINT  msg,
                                                              WPARAM  wParam,
                                                              LPARAM  lParam);

// ============================================================
//  Overlay internals (file-scope, single translation unit)
// ============================================================
namespace OverlayInternal
{
    // DirectX objects
    inline ID3D11Device*           g_pd3dDevice           = nullptr;
    inline ID3D11DeviceContext*    g_pd3dDeviceContext    = nullptr;
    inline IDXGISwapChain*         g_pSwapChain           = nullptr;
    inline ID3D11RenderTargetView* g_pMainRenderTargetView = nullptr;
    inline HWND                    g_hWnd                 = nullptr;

    // --------------------------------------------------------
    //  CreateRenderTarget
    // --------------------------------------------------------
    inline void CreateRenderTarget()
    {
        ID3D11Texture2D* pBackBuffer = nullptr;
        g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
        if (pBackBuffer)
        {
            g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr,
                                                  &g_pMainRenderTargetView);
            pBackBuffer->Release();
        }
    }

    // --------------------------------------------------------
    //  CleanupRenderTarget
    // --------------------------------------------------------
    inline void CleanupRenderTarget()
    {
        if (g_pMainRenderTargetView)
        {
            g_pMainRenderTargetView->Release();
            g_pMainRenderTargetView = nullptr;
        }
    }

    // --------------------------------------------------------
    //  CreateDeviceD3D
    // --------------------------------------------------------
    [[nodiscard]] inline bool CreateDeviceD3D(HWND hWnd)
    {
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount                        = 2;
        sd.BufferDesc.Width                   = 0;
        sd.BufferDesc.Height                  = 0;
        sd.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate.Numerator   = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.Flags                              = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        sd.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow                       = hWnd;
        sd.SampleDesc.Count                   = 1;
        sd.SampleDesc.Quality                 = 0;
        sd.Windowed                           = TRUE;
        sd.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;

        constexpr D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_0
        };
        D3D_FEATURE_LEVEL featureLevel{};

        HRESULT hr = ::D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            0, featureLevels, 2,
            D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice,
            &featureLevel, &g_pd3dDeviceContext);

        if (FAILED(hr))
            return false;

        CreateRenderTarget();
        return true;
    }

    // --------------------------------------------------------
    //  CleanupDeviceD3D
    // --------------------------------------------------------
    inline void CleanupDeviceD3D()
    {
        CleanupRenderTarget();
        if (g_pSwapChain)         { g_pSwapChain->Release();         g_pSwapChain         = nullptr; }
        if (g_pd3dDeviceContext)  { g_pd3dDeviceContext->Release();  g_pd3dDeviceContext  = nullptr; }
        if (g_pd3dDevice)         { g_pd3dDevice->Release();         g_pd3dDevice         = nullptr; }
    }

    // --------------------------------------------------------
    //  Window procedure
    // --------------------------------------------------------
    inline LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
            return true;

        switch (msg)
        {
        case WM_SIZE:
            if (g_pd3dDevice && wParam != SIZE_MINIMIZED)
            {
                CleanupRenderTarget();
                g_pSwapChain->ResizeBuffers(0,
                    static_cast<UINT>(LOWORD(lParam)),
                    static_cast<UINT>(HIWORD(lParam)),
                    DXGI_FORMAT_UNKNOWN, 0);
                CreateRenderTarget();
            }
            return 0;

        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
        }

        return ::DefWindowProcW(hWnd, msg, wParam, lParam);
    }
} // namespace OverlayInternal

// ============================================================
//  DrawLine  –  public helper for the draw callback
// ============================================================
inline void DrawLine(Vector2 start, Vector2 end, ImColor color, float thickness = 1.f)
{
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    if (!drawList)
        return;

    drawList->AddLine(
        ImVec2(start.x, start.y),
        ImVec2(end.x,   end.y),
        color,
        thickness);
}

// ============================================================
//  DrawBox  –  convenience helper
// ============================================================
inline void DrawBox(Vector2 topLeft, Vector2 bottomRight, ImColor color, float thickness = 1.f)
{
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    if (!drawList)
        return;

    drawList->AddRect(
        ImVec2(topLeft.x,     topLeft.y),
        ImVec2(bottomRight.x, bottomRight.y),
        color,
        0.f, 0, thickness);
}

// ============================================================
//  DrawText2D  –  convenience helper
// ============================================================
inline void DrawText2D(Vector2 pos, ImColor color, const char* text)
{
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    if (!drawList || !text)
        return;

    drawList->AddText(ImVec2(pos.x, pos.y), color, text);
}

// ============================================================
//  RunOverlay  –  blocking render loop.
//  Call once from main(); exits when the user presses END.
// ============================================================
inline void RunOverlay(void(*drawCallback)())
{
    using namespace OverlayInternal;

    // ----------------------------------------------------------
    //  Register & create the overlay window
    // ----------------------------------------------------------
    const wchar_t CLASS_NAME[] = L"GameOverlayESPClass";

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = ::GetModuleHandleW(nullptr);
    wc.lpszClassName = CLASS_NAME;
    ::RegisterClassExW(&wc);

    //  Extended styles:
    //    WS_EX_TRANSPARENT   – mouse events pass through
    //    WS_EX_LAYERED       – required for per-pixel alpha / colour-key
    //    WS_EX_TOPMOST       – always on top
    //    WS_EX_NOACTIVATE    – never steals focus
    constexpr DWORD exStyle = WS_EX_TRANSPARENT | WS_EX_LAYERED |
                               WS_EX_TOPMOST    | WS_EX_NOACTIVATE;
    constexpr DWORD style   = WS_POPUP;          // borderless

    g_hWnd = ::CreateWindowExW(
        exStyle,
        CLASS_NAME,
        L"GameOverlayESP",
        style,
        0, 0,
        screenWidth, screenHeight,
        nullptr, nullptr,
        wc.hInstance,
        nullptr);

    if (!g_hWnd)
        throw std::runtime_error("Failed to create overlay window");

    //  Keep window alpha at 255 so drawn ImGui elements are opaque,
    //  while DwmExtendFrameIntoClientArea composites alpha=0 pixels
    //  from the DX11 clear color as fully transparent.
    ::SetLayeredWindowAttributes(g_hWnd, RGB(0, 0, 0), 255, LWA_ALPHA);

    //  Extend glass frame to cover the entire client area so DWM
    //  composites ImGui's alpha-blended draws correctly.
    MARGINS margins{ -1, -1, -1, -1 };
    ::DwmExtendFrameIntoClientArea(g_hWnd, &margins);

    ::ShowWindow(g_hWnd, SW_SHOWDEFAULT);
    ::UpdateWindow(g_hWnd);

    // ----------------------------------------------------------
    //  Initialise DirectX 11
    // ----------------------------------------------------------
    if (!CreateDeviceD3D(g_hWnd))
    {
        CleanupDeviceD3D();
        ::DestroyWindow(g_hWnd);
        ::UnregisterClassW(CLASS_NAME, wc.hInstance);
        throw std::runtime_error("Failed to create D3D11 device");
    }

    // ----------------------------------------------------------
    //  Initialise Dear ImGui
    // ----------------------------------------------------------
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    ImGui::StyleColorsDark();
    // Make every ImGui window background transparent
    ImGui::GetStyle().Colors[ImGuiCol_WindowBg].w = 0.0f;

    ImGui_ImplWin32_Init(g_hWnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // ----------------------------------------------------------
    //  Render loop
    // ----------------------------------------------------------
    constexpr float CLEAR_COLOR[4] = { 0.f, 0.f, 0.f, 0.f };  // fully transparent
    bool running = true;
    MSG  msg{};

    while (running)
    {
        // Pump window messages
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
            if (msg.message == WM_QUIT)
                running = false;
        }

        // Exit on END key
        if (::GetAsyncKeyState(VK_END) & 0x8000)
            running = false;

        // Begin ImGui frame
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // User draw callback
        if (drawCallback)
            drawCallback();

        // End & render ImGui
        ImGui::Render();

        // Clear the back buffer (fully transparent)
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_pMainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_pMainRenderTargetView, CLEAR_COLOR);

        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0);  // vsync on (1); set to 0 to uncap
    }

    // ----------------------------------------------------------
    //  Cleanup
    // ----------------------------------------------------------
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(g_hWnd);
    ::UnregisterClassW(CLASS_NAME, wc.hInstance);
}
