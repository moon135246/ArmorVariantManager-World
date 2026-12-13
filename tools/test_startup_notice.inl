// Render using the same one-shot timer and foreground list as the game.
static void CheckNoticeTiming(auto& check){
 using ui::StartupNotice;
 StartupNotice standalone;
 standalone.ObserveHub(1,false);
 check(!standalone.Show(20000,true,false),"a probe before first Present does not start a notice");
 standalone.ObserveHub(21499,false);
 check(!standalone.Show(21499,true,false),"give the loader a grace period");
 standalone.ObserveHub(21500,false);
 check(standalone.Show(21500,true,false)&&standalone.Show(30499,true,false),"nine seconds start when actually drawn");
 check(!standalone.Show(30500,true,false)&&standalone.Finished(),"expires after nine seconds");
 standalone.ObserveHub(40000,false);
 check(!standalone.Show(40001,true,false),"another device or probe cannot replay the toast");

 StartupNotice disabled,opened,stalled,early,late,failed;
 check(!disabled.Show(1,false,false)&&disabled.Finished(),"opt-out wins before first frame");
 disabled.ObserveHub(2000,false);
 check(!disabled.Show(2000,true,false),"enabling from settings takes effect next launch");
 check(!opened.Show(1,true,true)&&opened.Finished(),"auto-open or manual panel opening consumes startup");
 opened.ObserveHub(2001,false);
 check(!opened.Show(2002,true,false),"closing an opened panel does not rearm");
 check(!stalled.Show(0,true,false)&&!stalled.Show(9000,true,false)&&stalled.Finished(),"no stale toast if probing stalls");
 early.ObserveHub(0,true);
 check(!early.Show(100,true,false)&&early.Finished(),"Hub loaded before first render");
 late.Show(0,true,false);late.ObserveHub(2200,false,true);
 check(!late.Show(2200,true,false),"installed but delayed Hub gets extra time");
 late.ObserveHub(4800,true);late.ObserveHub(6000,false);
 check(!late.Show(6000,true,false)&&late.Finished(),"late Hub permanently owns the hint");
 failed.Show(0,true,false);failed.ObserveHub(5000,false,true);
 check(failed.Show(5000,true,false),"a DLL that never loaded still permits standalone");
 failed.ObserveHub(5200,true);
 check(!failed.Show(5200,true,false)&&failed.Finished(),"Hub arriving while visible dismisses the notice");
 StartupNotice manual;
 manual.Show(0,true,false);manual.ObserveHub(2000,false);
 check(manual.Show(2000,true,false)&&!manual.Show(2100,true,true)&&!manual.Show(2300,true,false),"panel immediately consumes a visible toast");
}

static void CheckNoticeRendering(auto& check,const char* exportRoot){
 auto& io=ImGui::GetIO();
 Document doc;
 for(auto theme:{UiTheme::Basic,UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass}){
  for(int key:{0,VK_F8,VK_NEXT}){
   doc.menuKey=key;auto label=MenuKeyName(doc);
   check(!label.empty()&&(!key?label=="F9 / Home":(key!=VK_F8||label=="F8")),"use actual standalone key");
   io.DisplaySize=key==VK_NEXT?ImVec2(440,180):ImVec2(610,148);
   io.MousePos={82,54};
   ImGui::NewFrame();
   ui::paper::DrawStartupNotice(label.c_str(),key==VK_NEXT?1.7f:1.f,theme);
   ImGui::Render();
   auto* draw=ImGui::GetDrawData();
   check(draw->CmdListsCount==1&&draw->TotalVtxCount>90,"each theme renders the notice");
   check(!io.WantCaptureMouse&&!io.WantCaptureKeyboard&&!io.WantTextInput,"no input capture");
   bool fits=true;
   for(auto& v:draw->CmdLists[0]->VtxBuffer)
    fits&=v.pos.x>=24&&v.pos.y>=26&&v.pos.x<io.DisplaySize.x&&v.pos.y<io.DisplaySize.y;
   check(fits,"notice stays inside the viewport, including long keys and high scale");
   if(exportRoot){
    auto folder=std::string(exportRoot)+"/theme-"+std::to_string(static_cast<int>(theme))+"-"+std::to_string(key);
    SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",folder.c_str());SaveCurrentFrame();
    SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);
   }
  }
 }
 io.MousePos={-FLT_MAX,-FLT_MAX};
}
