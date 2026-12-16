#pragma once
#include <filesystem>

namespace worlddiff::part_physics {
void Install(const std::filesystem::path& plugins) noexcept;
void Tick() noexcept;
}
