#pragma once
#include <atomic>

struct IDXGISwapChain;

namespace worlddiff::hub {
// Zero keeps the original overlay active. Publish only after a successful
// registration. This is runtime state, never a replacement for Settings.cfg.
struct ToggleKeys {
 int first=0,second=0;
 bool Contains(int vk) const {return vk!=0&&(vk==first||vk==second);}
 bool operator==(const ToggleKeys&) const =default;
};
inline std::atomic<ToggleKeys> toggleKeys{};
// Protected by the app state mutex. While the worker confirms a change,
// ignore new bare press edges without publishing intermediate UI bindings.
inline ToggleKeys confirmingKeys{};
inline std::atomic<bool> pageVisible{false};
// Exempt exactly the page's own swap chain from the game's resize hook.
inline std::atomic<IDXGISwapChain*> pageSwap{};
inline bool OwnsPanel() { return toggleKeys.load().first != 0; }
void WorkerTick();
}
