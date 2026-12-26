#pragma once
#include "Dx12SceneDraw.h"
#include "NativeCoverage.h"
#include <filesystem>

struct ID3D11Device;
namespace worlddiff::scene_renderer {
void Tick(const std::filesystem::path&);
void NextFrame(bool dx12,ID3D11Device* device11=nullptr);
bool Admit(const ModelPolicy& owner,unsigned row,bool shown,bool resolved,bool controllerWins);
}
