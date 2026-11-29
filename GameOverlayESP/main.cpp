// ============================================================
//  main.cpp
//  GameOverlayESP  –  DirectX 11 / ImGui overlay + process
//  memory diagnostics demo targeting TargetDummy.exe.
//
//  Build:  x64 | Unicode | C++20
//  Exit:   Press END
// ============================================================

#include "Overlay.h"          // transparent overlay, draw helpers, math types
#include "MemoryManager.hpp"  // Windows API process-memory reader

#include <cstdint>
#include <cmath>
#include <iostream>

// ============================================================
//  Configurable pointer offsets
//  Adjust these to match your TargetDummy.exe layout.
// ============================================================
namespace Offsets
{
    constexpr uintptr_t dwEntityList   = 0x00000000;   // offset from module base to entity list ptr
    constexpr uintptr_t dwViewMatrix   = 0x00000000;   // offset from module base to view matrix
    constexpr uintptr_t m_hPawnHandle  = 0x00000000;   // offset from list entry to pawn handle/index
    constexpr uintptr_t m_vOrigin      = 0x00000000;   // offset from entity base to world position
}

// ============================================================
//  Demo-mode toggle
//  Set to true to test overlay rendering immediately without
//  TargetDummy.exe running.  Set to false for live memory reads.
// ============================================================
static bool useDemoCoordinates = true;

// ============================================================
//  Global instances
// ============================================================
static MemoryManager mem;
static uintptr_t     moduleBase = 0;

// ============================================================
//  GetEntity
//  Reads the entity pointer at index i from the entity list,
//  resolves the pawn handle, and returns the entity base.
//  Returns 0 if any step fails or the pointer is null.
// ============================================================
static uintptr_t GetEntity(size_t index)
{
    // 1. Read the entity list base pointer
    uintptr_t entityListAddr = moduleBase + Offsets::dwEntityList;
    uintptr_t listEntry = mem.Read<uintptr_t>(entityListAddr + index * sizeof(uintptr_t));

    if (!listEntry)
        return 0;

    // 2. Resolve the handle stored inside the list entry
    uintptr_t pawnHandle = mem.Read<uintptr_t>(listEntry + Offsets::m_hPawnHandle);
    if (!pawnHandle)
        return 0;

    // The handle encodes an index into the same entity array.
    // The low 15 bits are the entity index; mask & look up.
    constexpr uintptr_t HANDLE_INDEX_MASK = 0x7FFF;
    uintptr_t entityIndex = pawnHandle & HANDLE_INDEX_MASK;

    uintptr_t entityBase = mem.Read<uintptr_t>(entityListAddr + entityIndex * sizeof(uintptr_t));
    if (!entityBase)
        return 0;

    return entityBase;
}

// ============================================================
//  GetEntityPosition
//  Reads a Vector3 world-space origin from the entity.
// ============================================================
static Vector3 GetEntityPosition(uintptr_t entity)
{
    return mem.Read<Vector3>(entity + Offsets::m_vOrigin);
}

// ============================================================
//  WorldToScreen
//  Projects a 3D world point into 2D screen pixel coordinates
//  using a 4x4 view-projection matrix.
//  Returns {-1.f, -1.f} (and sets *outVisible = false if provided)
//  when the point is behind the camera (w < 0.01f).
// ============================================================
static Vector2 WorldToScreen(const Vector3& pos, view_matrix_t matrix, bool* outVisible = nullptr)
{
    // Multiply [pos | 1] by the view-projection matrix
    float w = matrix(2, 0) * pos.x +
              matrix(2, 1) * pos.y +
              matrix(2, 2) * pos.z +
              matrix(2, 3);

    if (w < 0.01f)
    {
        if (outVisible)
            *outVisible = false;
        return { -1.f, -1.f };
    }

    if (outVisible)
        *outVisible = true;

    float x = matrix(0, 0) * pos.x +
              matrix(0, 1) * pos.y +
              matrix(0, 2) * pos.z +
              matrix(0, 3);

    float y = matrix(1, 0) * pos.x +
              matrix(1, 1) * pos.y +
              matrix(1, 2) * pos.z +
              matrix(1, 3);

    // NDC -> screen pixels
    return {
        (screenWidth  / 2.f) + (screenWidth  / 2.f) * x / w,
        (screenHeight / 2.f) - (screenHeight / 2.f) * y / w
    };
}

// ============================================================
//  Demo coordinates
//  Used when useDemoCoordinates == true so the overlay can be
//  visually tested without a live process.
// ============================================================
static constexpr Vector2 k_demoPoints[] =
{
    { 400.f,  200.f },
    { 600.f,  350.f },
    { 800.f,  500.f },
    { 1000.f, 300.f },
    { 1200.f, 600.f },
    { 1400.f, 250.f },
    { 1600.f, 480.f },
    { 300.f,  700.f },
};

// Top-centre origin for all lines
static constexpr Vector2 k_topCenter = { static_cast<float>(screenWidth) / 2.f, 0.f };

// ============================================================
//  MyDrawings
//  The draw callback invoked every frame by the render loop.
// ============================================================
static void MyDrawings()
{
    // ----------------------------------------------------------
    //  Demo mode: draw pre-defined 2-D points
    // ----------------------------------------------------------
    if (useDemoCoordinates)
    {
        for (const auto& pt : k_demoPoints)
            DrawLine(k_topCenter, pt, Colors::Red, 4.f);

        // Optional: HUD label
        DrawText2D({ 10.f, 10.f }, Colors::Yellow,
                   "[DEMO MODE]  Press END to exit  |  Set useDemoCoordinates=false for live reads");
        return;
    }

    // ----------------------------------------------------------
    //  Live mode: iterate entity list and draw world-to-screen
    //  lines to each valid entity.
    // ----------------------------------------------------------
    view_matrix_t viewMatrix = mem.Read<view_matrix_t>(moduleBase + Offsets::dwViewMatrix);

    for (size_t i = 0; i < 64; i++)
    {
        uintptr_t entity = GetEntity(i);
        if (!entity)
            continue;

        Vector3 worldPos = GetEntityPosition(entity);

        bool    visible = false;
        Vector2 screenPos = WorldToScreen(worldPos, viewMatrix, &visible);

        if (!visible)
            continue;

        DrawLine(k_topCenter, screenPos, Colors::Red, 4.f);
    }
}

// ============================================================
//  main
// ============================================================
int main()
{
    std::wcout << L"[GameOverlayESP]  Starting up...\n";
    std::wcout << L"[GameOverlayESP]  Press END to exit.\n";

    // ----------------------------------------------------------
    //  Attempt to attach to the target process
    // ----------------------------------------------------------
    if (mem.Attach(L"TargetDummy.exe"))
    {
        moduleBase = mem.GetModuleBase(L"TargetDummy.exe");
        if (moduleBase == 0)
        {
            std::wcerr << L"[GameOverlayESP]  Could not find TargetDummy.exe module base!\n";
        }
        else
        {
            std::wcout << L"[GameOverlayESP]  Module base: 0x"
                       << std::hex << moduleBase << std::dec << L'\n';
            useDemoCoordinates = false;  // switch to live reads
        }
    }
    else
    {
        std::wcerr << L"Failed to find or open process!\n";
        std::wcout << L"[GameOverlayESP]  Running in DEMO MODE.\n";
        // useDemoCoordinates remains true – overlay still renders
    }

    // ----------------------------------------------------------
    //  Launch the overlay render loop (blocking until END key)
    // ----------------------------------------------------------
    try
    {
        RunOverlay(MyDrawings);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "[GameOverlayESP]  Fatal error: " << ex.what() << '\n';
        return 1;
    }

    std::wcout << L"[GameOverlayESP]  Shutting down cleanly.\n";
    return 0;
}
