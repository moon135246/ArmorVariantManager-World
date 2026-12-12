#pragma once
// The game and the Hub UI thread have independent renderers and font atlases.
// Include in every translation unit of the DLL, including the ImGui backends.
struct ImGuiContext;
inline thread_local ImGuiContext* worldDiffCurrentContext = nullptr;
#define GImGui worldDiffCurrentContext
