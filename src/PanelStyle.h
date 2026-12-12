#pragma once
#include "imgui.h"

namespace worlddiff::overlay {
struct EmbeddedPage {
 float dpi=1.f;
};
inline EmbeddedPage* CurrentPage(){
 return static_cast<EmbeddedPage*>(ImGui::GetIO().UserData);
}

inline void ApplyPanelStyle(){
 ImGui::StyleColorsDark();auto& st=ImGui::GetStyle();st.WindowRounding=12;st.ChildRounding=8;st.FrameRounding=6;st.PopupRounding=8;st.GrabRounding=5;st.WindowBorderSize=1;st.ChildBorderSize=1;st.FramePadding={9,6};st.ItemSpacing={10,8};st.ScrollbarSize=14;
 auto* co=st.Colors;co[ImGuiCol_WindowBg]={.078f,.094f,.125f,.97f};co[ImGuiCol_ChildBg]={.122f,.149f,.188f,.98f};co[ImGuiCol_Border]={.24f,.29f,.36f,.8f};co[ImGuiCol_Text]={.945f,.957f,.972f,1};co[ImGuiCol_TextDisabled]={.60f,.66f,.72f,1};co[ImGuiCol_FrameBg]={.145f,.18f,.227f,1};co[ImGuiCol_Button]={.13f,.30f,.35f,1};co[ImGuiCol_ButtonHovered]={.18f,.45f,.51f,1};co[ImGuiCol_ButtonActive]={.23f,.62f,.68f,1};co[ImGuiCol_Header]={.13f,.30f,.35f,1};co[ImGuiCol_HeaderHovered]={.18f,.45f,.51f,1};co[ImGuiCol_HeaderActive]={.23f,.55f,.61f,1};co[ImGuiCol_CheckMark]={.33f,.72f,.78f,1};co[ImGuiCol_SliderGrab]=co[ImGuiCol_CheckMark];co[ImGuiCol_TabSelected]={.13f,.30f,.35f,1};
}
}
