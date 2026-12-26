#pragma once
#include "RenderPolicy.h"
#include <filesystem>

struct ID3D11Device;
namespace worlddiff::dx11_dissolve {
void NextFrame(ID3D11Device* device);
void Tick(const std::filesystem::path& folder);
bool Admit(const ModelPolicy&,unsigned,bool shown,bool resolved,bool controllerWins);
}
