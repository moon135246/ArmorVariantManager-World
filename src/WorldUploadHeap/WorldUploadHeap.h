// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>

namespace worldheap {
struct Status {
    int mode = 192;        // next start: 192 = off, 0 = auto, otherwise manual MiB
    int recommended = 192;
    int actual = 0;        // zero until verified
    int target = 192;      // chosen for this process
    bool restart = false;
    std::wstring owner, reason;
};
// Once, on the plugin worker before normal initialization. Never from DllMain.
void start(const char* owner) noexcept;
// Live UI visibility only. Unknown or still initializing renderers stay hidden.
bool dx12Active() noexcept;
Status status(bool english);
bool configure(int mode) noexcept;
}
