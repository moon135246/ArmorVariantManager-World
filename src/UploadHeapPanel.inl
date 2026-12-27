// SPDX-License-Identifier: GPL-3.0-only
// Neither Settings.cfg nor AVM's pause and restore controls own this setting.
void UploadHeapPanel(){
 const bool en=i18n::English();
 SectionTitle(Tr("DX12 临时上传缓冲"));
 static thread_local worldheap::Status info;
 static thread_local bool previousEnglish=false,saveFailed=false;
 static thread_local ULONGLONG refreshAt=0;
 auto& pending=Get().uploadConfirmFrom;
 const auto now=GetTickCount64();
 // During confirmation, cancel immediately if the other panel changes the mode.
 // status() only reads shared memory. No disk access until explicit confirmation.
 if(pending>=0||now>=refreshAt||en!=previousEnglish){
  try { info=worldheap::status(en); }
  catch(...){pending=-1;refreshAt=0;ImGui::TextWrapped("%s",Tr("暂时无法读取上传缓冲状态。"));return;}
  if(pending!=info.mode)pending=-1;
  previousEnglish=en;
  refreshAt=now+1000;
 }
 auto save=[&](int mode){
  pending=-1;
  saveFailed=!worldheap::configure(mode);
  refreshAt=0;
 };
 const char* warning=Tr("1024 MiB 仅供手动实验，额外占用 832 MiB 内存。内存不足时请选较小容量。");
 struct Option {int mode;const char* label;};
 const Option options[]={{192,Tr("关闭（原版 192 MiB）")},{0,Tr("自动（按硬件推荐）")},
                         {256,"256 MiB"},{320,"320 MiB"},{384,"384 MiB"},{512,"512 MiB"},
                         {1024,Tr("1024 MiB（实验）")}};
 const char* preview=Tr("未知");
 for(auto& o:options)if(info.mode==o.mode)preview=o.label;
 ImGui::SetNextItemWidth(std::min(S(310),ImGui::GetContentRegionAvail().x));
 if(SidebarCombo("##WorldUploadHeap",preview,ImGuiComboFlags_HeightLarge)){
  for(auto& o:options){
   const bool selected=info.mode==o.mode;
   // Reselecting the same mode acknowledges an interrupted startup.
   if(ImGui::Selectable(o.label,selected)){
    if(o.mode==1024){pending=info.mode;saveFailed=false;}
    else save(o.mode);
   }
   if(o.mode==1024)Tip(warning);
   if(selected)ImGui::SetItemDefaultFocus();
  }
  ImGui::EndCombo();
 }
 ImGui::PushTextWrapPos();
 const bool confirming=pending>=0;
 if(confirming){
  ImGui::PushID("upload-confirm");
  ImGui::PushStyleColor(ImGuiCol_Text,danger);
  ImGui::TextUnformatted(warning);
  ImGui::PopStyleColor();
  if(Button(Tr("确认 1024 MiB"),0,ButtonTone::Primary))save(1024);
  const char* cancel=Tr("取消");
  if(ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+ImGui::CalcTextSize(cancel).x+
      2*ImGui::GetStyle().FramePadding.x<=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x)
   ImGui::SameLine();
  if(Button(cancel))pending=-1;
  ImGui::PopID();
 }
 if(saveFailed){
  ImGui::PushStyleColor(ImGuiCol_Text,danger);
  ImGui::TextUnformatted(Tr("未能保存共享设置，请检查写入权限。"));
  ImGui::PopStyleColor();
 }
 else if(!confirming&&info.restart){
  ImGui::PushStyleColor(ImGuiCol_Text,accent);
  ImGui::TextUnformatted(Tr("重启游戏后将重新核对所选容量。"));
  ImGui::PopStyleColor();
 }
 auto capacity=[](int mib)->std::string{return mib>0?std::to_string(mib)+" MiB":Tr("未核实");};
 ImGui::Text(Tr("本次实际 %s  ·  启动目标 %s  ·  推荐 %s"),capacity(info.actual).c_str(),
             capacity(info.target).c_str(),capacity(info.recommended).c_str());
 if(!info.owner.empty())ImGui::Text(Tr("本次由 %s 管理"),Utf8(info.owner).c_str());
 if(!info.reason.empty())ImGui::TextUnformatted(Utf8(info.reason).c_str());
 ImGui::TextUnformatted(Tr("与外观管理器共享。自动模式按内存和显卡预算选择，最高 512 MiB，核显保持原版。"));
 if(!confirming&&(info.mode==1024||info.target==1024))ImGui::TextUnformatted(warning);
 ImGui::TextUnformatted(Tr("扩容可为大型换装留出更多上传空间，尚未证实能加快加载。"));
 ImGui::PopTextWrapPos();
}
