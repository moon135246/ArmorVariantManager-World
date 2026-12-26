#pragma once
#include "../Dx11Material.h"
#include <string>

namespace worlddiff::dx11_dissolve {
inline std::string Fields(Surface s){
    std::string fields="#define MATERIAL_VERTEX_FIELDS(F)";
    std::string mix="\n#define MATERIAL_INTERPOLATE(o,p,w)";
    auto member=[&](const char* name,const char* semantic,const char* type="float4"){
        fields+=" F("+std::string(type)+","+name+","+semantic+"0)";
        const std::string f=name;
        mix+=" o."+f+"=p[0]."+f+"*w.x+p[1]."+f+"*w.y+p[2]."+f+"*w.z;";
    };
    member("clipPosition","SV_POSITION");
    if(Lit(s)){
        member("world","WorldPosition","float3");member("n","WorldNormal");
        member("t","WorldTangent");member("b","WorldBiNormal");
    }
    member("uv","UV_Pack");
    if(s==Surface::ColorGI||s==Surface::ColorGITint)member("gi","VertexGI");
    if(Tint(s))member("tint","VertexColor");
    // The final native register is packed integer data. Mirror DX12's
    // provoking vertex rule. Float interpolation would destroy its bits.
    fields+=" F(uint4,param,GenericParam0)";
    mix+=" o.param=p[0].param;";
    return fields+mix+"\n#define SILVER_GAME_FIELD 1\n"
           "#define WORLDDIFF_DX11_PACKED 1\n"
           "#define DISSOLVE_POSITIONS_REGISTER register(t123)\n"
           "#define DISSOLVE_SETTINGS_REGISTER register(b13)\n";
}
} // namespace worlddiff::dx11_dissolve
