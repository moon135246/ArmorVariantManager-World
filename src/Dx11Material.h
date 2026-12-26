#pragma once
#include <algorithm>
#include <string_view>

namespace worlddiff::dx11_dissolve {
enum class Surface : unsigned { Unknown, Depth, DepthTint, Color, ColorTint, ColorGI, ColorGITint };
inline bool Lit(Surface s){return s>=Surface::Color&&s<=Surface::ColorGITint;}
inline bool Tint(Surface s){return s==Surface::DepthTint||s==Surface::ColorTint||s==Surface::ColorGITint;}

// Steam 421810. Grouped by reflected VS output, not the user's material
// name. Each family has the same depth and color layouts for all three
// skin weights. A shared compiled shader can have a surprising alias, e.g.
// FakeSphere on armor. Never infer a layout from CBModel or MRT count alone.
inline Surface Signature(std::string_view name){
    using namespace std::literals;
    constexpr auto skin="_MeshVertexShader_MeshSkin"sv;
    constexpr auto link="Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShader"sv;
    const auto split=name.find(skin);
    if(split==name.npos)return {};
    auto head=name.substr(0,split);
    name.remove_prefix(split+skin.size());
    if(name.empty()||(name[0]!='1'&&name[0]!='4'&&name[0]!='8'))return {};
    name.remove_prefix(1);
    if(!name.starts_with(link))return {};
    name.remove_prefix(link.size());
    auto cut=head.rfind('_');
    if(cut==head.npos)return {};
    const auto family=head.substr(0,cut),pass=head.substr(cut+1);
    const bool depth=pass=="Depth";
    if(depth){
        constexpr auto prefix="Depth_RenderDepth"sv;
        if(!name.starts_with(prefix))return {};
        name.remove_prefix(prefix.size());
        if(name.ends_with("ShadowCast"))name.remove_suffix("ShadowCast"sv.size());
        if(!name.empty()&&name!="AlphaDither"&&name!="AlphaTest"&&name!="AlphaDitherAlphaTest")return {};
    }else{
        if(pass!="General"&&pass!="AlphaTest"&&pass!="AlphaDither"&&pass!="AlphaDitherAlphaTest"&&pass!="Water")return {};
        if(name!="General_RenderDeferred"&&name!="General_RenderTransparent")return {};
    }
    constexpr std::string_view Color[]{
        "Dummy_Sky_Mt","EC021_Mt","EC_Mt","EMS_Mt","FakeEye_Mt","FakeInnerEmit_Mt","FakeLens_Mt",
        "FakeRefraction_Mt","FlagWave_Blend_Mt","FlagWave_Mt","Fur_Mt","Furniture_Mt",
        "Iridescent_Blend_Mt","IvyFloor_Mt","MaterialDummy","MaterialNull","NPC_EditFace_Mt","NPC_Eye_Mt",
        "NPC_Face_Mt","NPC_Skin_Mt","Niku_Mt","PL_Eye_Mt","PL_Skin_Mt","PL_Wp_Mt","SCR_Ice_Blend_Mt",
        "SCR_Ice_Blend_NoFur_Mt","SCR_Ice_Mt","SCR_Water_NoLit_Mt","Simple_Mt","SlantFloor_Mt",
        "Standard_Blend_Mt","Standard_Blend_NoFur_Mt","Standard_Chain_Mt","Standard_Mt","Test_Mt",
        "VFX_FakeInner_Mt","VFX_SandFall_Mt"
    };
    constexpr std::string_view ColorTint[]{
        "Array_Mt","Burn_Mt","Flow_Dir_Mt","Flow_Lava_Mt","Landscape_Flow_Mt","Landscape_Mt",
        "MaterialDebugDisp","NPC_Hair_Mt","NPC_Mt","PL_EditFace_Mt","PL_Hair_Mt","PL_Mt","Uber_Ice_Mt",
        "Uber_Mt","VFX_DebufBody_Mt","VFX_Ice_Mt"
    };
    constexpr std::string_view ColorGI[]{
        "FakeSphere_Mt","SCR_Water_Mt","Transparent_Mt","VFX_Aurora_Mt","VFX_DistDispW_Mt",
        "VFX_DistDisp_Mt","VFX_Flood_Mt","VFX_TornadoOp_Mt","VFX_Tornado_Mt","VFX_VATDist_Mt"
    };
    constexpr std::string_view ColorGITint[]{
        "BTK001_Mt","EM002_Mt","EM011_Mt","EM024_Mt","EM032_Mt","EM036_Mt","EM044_Mt","EM057_Mt",
        "EM063_Mt","EM080_01_Mt","EM080_Mt","EM100_01_Mt","EM100_Mt","EM102_Mt","EM103_Mt","EM105_EVC_Mt",
        "EM105_Mt","EM106_Mt","EM109_Mt","EM111_Mt","EM115_Mt","EM117_Mt","EM118_Mt","EM124_Mt","EM125_Mt",
        "EM_Mt","OZK001_Mt","SKM001_Mt","SZK001_Mt","TMG001_Mt","VFX_DispWave_Mt","VFX_EmissiveFog_Mt",
        "VFX_Water_Mt"
    };
    auto matches=[&](const auto& group){return std::binary_search(std::begin(group),std::end(group),family);};
    if(matches(Color))return depth?Surface::Depth:Surface::Color;
    if(matches(ColorTint))return depth?Surface::DepthTint:Surface::ColorTint;
    if(matches(ColorGI))return depth?Surface::Depth:Surface::ColorGI;
    if(matches(ColorGITint))return depth?Surface::DepthTint:Surface::ColorGITint;
    return {};
}
} // namespace worlddiff::dx11_dissolve
