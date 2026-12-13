#pragma once
#include <atomic>
#include <cstdint>
#include <optional>

namespace worlddiff::overlay {
// A process gets one startup notice, even across swap-chain recreation.
// Only the game render thread touches shownAt. The first frame publishes
// frameAt to the worker via Checking. Dismissal can come from either thread.
class StartupNotice {
 enum class Stage { Pending, Checking, Standalone, Done };
 std::atomic<Stage> stage{Stage::Pending};
 uint64_t frameAt=0;
 std::optional<uint64_t> shownAt;
public:
 void Dismiss(){stage.store(Stage::Done);}
 bool Finished()const{return stage.load()==Stage::Done;}
 bool Checking()const{return stage.load()==Stage::Checking;}

 // Worker only. A loaded Hub owns its hint even before registration, if
 // registration fails, or if the user has disabled the hint in the Hub.
 void ObserveHub(uint64_t now,bool loaded,bool awaitingDll=false){
  if(loaded){Dismiss();return;}
  Stage expected=Stage::Checking;
  if(Checking()&&now>=frameAt+(awaitingDll?5000:1500))
   stage.compare_exchange_strong(expected,Stage::Standalone);
 }

 // Render thread only. Wait for a fresh negative worker probe after the
 // first usable frame, never for the age of the game or the D3D device.
 bool Show(uint64_t now,bool enabled,bool panelOpen){
  if(!enabled||panelOpen){Dismiss();return false;}
  auto current=stage.load();
  if(current==Stage::Done)return false;
  if(current==Stage::Pending){
   frameAt=now;
   stage.compare_exchange_strong(current,Stage::Checking);
   return false;
  }
  if(!shownAt){
   if(now-frameAt>=9000){Dismiss();return false;} // no late replay after a stalled startup
   if(current!=Stage::Standalone)return false;
   shownAt=now;
  }
  if(now-*shownAt>=9000){Dismiss();return false;}
  return !Finished();
 }
};
inline StartupNotice startupNotice;
}
