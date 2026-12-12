#include "Transform.h"
#include "State.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <charconv>
#include "CustomCondition.inl"
namespace worlddiff::app {
const char* ConditionName(ConditionKind kind){
 const char* names[]={"收刀与拔刀","太刀练气","双刀状态","操虫棍灯数","强化状态","猎人血量","武器种类","动作 LMT","弓蓄力等级","大锤蓄力等级","盾斧形态","斩斧形态","其他武器","自定义条件"};
 int n=(int)kind;return n>=0&&n<(int)ConditionKind::Count?names[n]:"未知条件";
}
const char* WeaponName(int weapon){
 // MHW weaponType order, which differs from the menu's display order.
 const char* names[]={"大剑","片手剑","双刀","太刀","大锤","狩猎笛","长枪","铳枪","斩斧","盾斧","操虫棍","弓","重弩","轻弩"};
 return weapon>=0&&weapon<14?names[weapon]:"不限武器";
}
bool ValidCondition(const Condition& c){
 if((int)c.kind<0||c.kind>=ConditionKind::Count||c.weapon < -1||c.weapon>13)return false;
 if(c.kind==ConditionKind::Custom)return c.weapon==-1&&c.expression.Valid();
 if(c.latch&&c.kind!=ConditionKind::Health)return false;
 switch(c.kind){
 case ConditionKind::WeaponState:case ConditionKind::Enhanced:return c.state>=0&&c.state<=1;
 case ConditionKind::ChargeBlade:return c.state>=0&&c.state<=6;
 case ConditionKind::SwitchAxe:return c.state>=0&&c.state<=3;
 case ConditionKind::LongSword:return c.state>=0&&c.state<=5;
 case ConditionKind::DualBlades:return c.state>=0&&c.state<=2;
 case ConditionKind::InsectGlaive:case ConditionKind::HammerCharge:return c.state>=0&&c.state<=3;
 case ConditionKind::BowCharge:return c.state>=1&&c.state<=4;
 case ConditionKind::Health:return std::isfinite(c.healthMin)&&std::isfinite(c.healthMax)&&c.healthMin>=0&&c.healthMax<=100&&c.healthMin<=c.healthMax&&(!c.lowerOpen||c.healthMin<c.healthMax);
 case ConditionKind::WeaponType:return c.weapon>=0;
 case ConditionKind::OtherWeapons:return c.weapon==-1&&c.state==0;
 case ConditionKind::ActionLmt:return c.minimum>=0&&c.maximum>=c.minimum&&c.maximum<=0x7fffffff;
 default:return false;
 }
}
bool Matches(const Condition& c,const PlayerSnapshot& p){
 if(!p.entity||!ValidCondition(c)||(c.weapon>=0&&p.weapon!=c.weapon))return false;
 switch(c.kind){
 // Confirmed by the live hub idle (LMT 1) and reference combat motion 49265.
 // The reference README inverts its prose for ID30/31; use motion semantics.
 case ConditionKind::WeaponState:return p.savePreview?c.state==0:p.lmt>=0&&(c.state==0?p.lmt<0x8000:p.lmt>=0x8000);
 case ConditionKind::LongSword:return UsesWeaponState(p,3)&&p.spirit>=0&&p.spirit<=3&&(c.state<4?p.spirit==c.state:p.spirit>=c.state-3);
 case ConditionKind::DualBlades:
  if(!UsesWeaponState(p,2))return false;
  if(c.state==1)return p.demon==1;
  if(c.state==2)return p.demon==0&&p.archdemon==1;
  return p.demon==0&&p.archdemon==0;
 case ConditionKind::InsectGlaive:return UsesWeaponState(p,10)&&ExtractCount(p.extracts)==c.state;
 case ConditionKind::BowCharge:return UsesWeaponState(p,11)&&p.bowCharge==c.state;
 case ConditionKind::HammerCharge:return UsesWeaponState(p,4)&&p.hammerCharge==c.state;
 // Base form bindings remain a per-group fallback for 1.1.0 presets. A
 // configured enhanced state is sorted before the base at equal priority.
 case ConditionKind::ChargeBlade:return UsesWeaponState(p,9)&&(c.state<2?p.chargeBladeMode==c.state:ChargeBladeState(p)==c.state);
 case ConditionKind::SwitchAxe:return UsesWeaponState(p,8)&&(c.state<2?p.switchAxeMode==c.state:SwitchAxeState(p)==c.state);
 case ConditionKind::Enhanced:{
  if(p.weapon==3&&p.spirit>=0&&p.spirit<=3)return (p.spirit==3)==(c.state==1);
  if(p.weapon==2&&p.archdemon>=0&&p.archdemon<=1)return (p.archdemon==1)==(c.state==1);
  return false;
 }
 case ConditionKind::Health:return std::isfinite(p.healthPercent)&&p.healthPercent>=0&&p.healthPercent<=100&&(c.lowerOpen?p.healthPercent>c.healthMin:p.healthPercent>=c.healthMin)&&p.healthPercent<=c.healthMax&&(!c.latch||p.healthPercent>0);
 case ConditionKind::WeaponType:return p.weapon==c.weapon;
 case ConditionKind::OtherWeapons:return p.weapon>=0&&p.weapon<=13; // Scope exclusions are evaluated with the configured rules.
 case ConditionKind::Custom:return c.expression.Evaluate(p)==Truth::Yes;
 case ConditionKind::ActionLmt:return p.lmt>=c.minimum&&p.lmt<=c.maximum;
 default:return false;
 }
}
std::string DescribeCondition(const Condition& c){
 if(c.kind==ConditionKind::OtherWeapons)return ConditionName(c.kind);
 std::ostringstream s;s<<ConditionName(c.kind)<<" · ";
 switch(c.kind){
 case ConditionKind::WeaponState:s<<(c.state?"拔刀":"收刀");break;
 case ConditionKind::LongSword:{const char* n[]={"无刃","白刃","黄刃","红刃","白刃及以上","黄刃及以上"};s<<n[std::clamp(c.state,0,5)];break;}
 case ConditionKind::DualBlades:{const char* n[]={"普通（无鬼人化/强化）","鬼人化","鬼人强化"};s<<n[std::clamp(c.state,0,2)];break;}
 case ConditionKind::InsectGlaive:{const char* names[]={"无精华","一灯","二灯","三灯齐全"};s<<names[std::clamp(c.state,0,3)];break;}
 case ConditionKind::BowCharge:s<<BowChargeName(c.state);break;
 case ConditionKind::HammerCharge:s<<c.state<<" 段";break;
 case ConditionKind::ChargeBlade:case ConditionKind::SwitchAxe:{auto slots=TransformSlots(TransformCategory(c.kind));s<<slots[std::clamp(c.state,0,(int)slots.size()-1)].name;break;}
 case ConditionKind::Enhanced:s<<(c.state?"强化中":"未强化");break;
 case ConditionKind::Health:s<<(c.lowerOpen?"(":"[")<<c.healthMin<<"%, "<<c.healthMax<<"%]"<<(c.latch?" · 触发后保持":"");break;
 case ConditionKind::WeaponType:s<<WeaponName(c.weapon);break;
 case ConditionKind::Custom:s<<c.expression.Text()<<(c.latch?" · 触发后保持":"");break;
 case ConditionKind::ActionLmt:s<<c.minimum<<" ~ "<<c.maximum;break;
 default:break;
 }
 if(c.weapon>=0&&c.kind!=ConditionKind::WeaponType)s<<" · "<<WeaponName(c.weapon);
 return s.str();
}
bool ValidateTransform(const TransformRule& r,const Document& d,std::string* reason){
 auto fail=[&](const char* message){if(reason)*reason=message;return false;};
 if(r.name.empty()||r.name.size()>160||r.name.find_first_of("\r\n\t")!=std::string::npos)return fail("请填写有效的规则名称");
 if(r.scope.empty()||r.scope.size()>128||r.priority<1||r.priority>99||!ValidCondition(r.condition))return fail("请检查条件范围和优先级");
 if(r.controllerId < -1||r.controllerId>65535||
    (r.controllerId>=0&&(r.condition.kind!=ConditionKind::Custom||r.targets.size()!=1)))
  return fail("进阶规则需要绑定原网格分组的一个预设");
 if(r.targets.size()>64)return fail("最多选择 64 个目标分组");
 std::set<uint64_t> seen;
 for(auto& target:r.targets){
  if(!seen.insert(target.group).second)return fail("同一规则内，每个分组只能选择一个预设");
  const Group* g=nullptr;for(auto& x:d.groups)if(x.id==target.group&&x.scope==r.scope)g=&x;
  if(!g)return fail("目标分组已不存在");
  if(r.controllerId>=0&&(g->motionKind!=MotionGroupKind::Advanced||g->motionId!=r.controllerId||!target.preset))
   return fail("进阶规则的网格 ID 与目标不符");
  if(target.stockBase&&(!g->main||!target.preset))return fail("基础预设必须来自主列表");
  if(target.preset&&std::none_of(g->presets.begin(),g->presets.end(),[&](auto& p){
   return p.id==target.preset&&(!target.stockBase||p.stockMotionBase);
  }))return fail("请选择有效的目标预设");
 }
 return true;
}
namespace {
uint64_t Signature(const TransformRule& r){
 if(r.condition.kind==ConditionKind::Custom){
  // No per-frame string conversions for the imported rule table.
  uint64_t hash=1469598103934665603ull;
  auto add=[&](uint64_t value){hash=(hash^value)*1099511628211ull;};
  for(unsigned char ch:r.scope)add(ch);
  add(r.id);add(r.controllerId+1);add(r.priority);add(r.enabled);add(r.condition.latch);
  for(unsigned char ch:r.condition.expression.Text())add(ch);
  for(const auto& t:r.targets){add(t.group);add(t.preset);add(t.stockBase);}
  return hash;
 }
 std::ostringstream s;auto& c=r.condition;
 s<<r.scope<<' '<<r.enabled<<' '<<(int)c.kind<<' '<<c.state<<' '<<c.weapon<<' '<<c.minimum<<' '<<c.maximum<<' '<<c.healthMin<<' '<<c.healthMax<<' '<<c.lowerOpen<<' '<<c.latch;
 for(auto& t:r.targets)s<<' '<<t.group<<' '<<t.preset<<' '<<t.stockBase;
 uint64_t h=1469598103934665603ull;for(unsigned char ch:s.str())h=(h^ch)*1099511628211ull;return h;
}
bool TransformAutomation(const Document& d){return d.enabled&&d.transformsEnabled&&!d.hotkeysEnabled;}
bool EnabledRule(const Document& d,const TransformRule& rule){
 const int category=TransformCategory(rule.condition.kind);
 const bool fallback=rule.condition.kind==ConditionKind::OtherWeapons;
 if((category<0&&!fallback)||!rule.enabled)return false;
 if(auto mode=d.transformModes.find(rule.scope);mode!=d.transformModes.end()){
  const auto& setting=mode->second;
  if(!setting.enabled)return false;
  if(fallback){
   if(!UsesWeaponTransformMode(setting))return false;
  }else if(setting.parallel?!setting.categories[category]:setting.selected!=category)return false;
 }
 return ValidateTransform(rule,d);
}
TransformWinner Winner(const TransformRuntime& rt,uint64_t group){
 auto found=rt.activePresets.find(group);
 return found==rt.activePresets.end()?TransformWinner{}:found->second;
}
// All enabled rows for one imported ID form one decision. Evaluate before
// normal preset arbitration so a later catch-all cannot overwrite a held
// result or conceal an unavailable input. The target group also scopes the ID.
struct ControllerDecision {
 uint64_t signature=1469598103934665603ull,winner=0;
 bool available=true,hold=false;
};
std::map<uint64_t,ControllerDecision> ControllerWinners(const std::vector<const TransformRule*>& ordered,
                                                       TransformRuntime& rt,const PlayerSnapshot& p){
 std::map<uint64_t,ControllerDecision> decisions;
 const bool healthKnown=p.healthPercent>=0&&p.healthPercent<=100;
 for(auto* r:ordered)if(r->controllerId>=0){
  auto& decision=decisions[r->targets.front().group];
  decision.signature=(decision.signature^rt.signatures.at(r->id))*1099511628211ull;
  const auto result=r->condition.expression.Evaluate(p,true);
  if(result==Truth::Unknown||(r->condition.latch&&!healthKnown))decision.available=false;
  if(!decision.winner&&result==Truth::Yes){
   decision.winner=r->id;
   decision.hold=r->condition.latch;
  }
 }
 std::erase_if(rt.controllers,[&](const auto& entry){
  const auto found=decisions.find(entry.first);
  return found==decisions.end()||found->second.signature!=entry.second.signature;
 });
 for(auto& [group,decision]:decisions){
  if(!decision.available){decision.winner=0;continue;}
  if(p.savePreview||!healthKnown||p.healthPercent<=0)continue;
  if(auto held=rt.controllers.find(group);held!=rt.controllers.end())decision.winner=held->second.winner;
  else if(decision.hold)rt.controllers[group]={decision.signature,decision.winner};
 }
 return decisions;
}
bool DrivesGroup(const TransformRule& rule,uint64_t group){
 return std::any_of(rule.targets.begin(),rule.targets.end(),[&](const auto& target){
  return target.group==group&&target.preset&&!target.stockBase;
 });
}
}
void EvaluateTransforms(const Document& d,TransformRuntime& rt,const PlayerSnapshot& p,
                        const Document* switches,const std::string* scope){
 const bool sceneChanged=p.savePreview!=rt.player.savePreview;
 rt.player=p;rt.activePresets.clear();rt.activeStockBases.clear();rt.activeRules.clear();rt.matchingOtherWeapons.clear();
 const bool contextChanged=sceneChanged||!p.entity||p.entity!=rt.previousEntity||
     (p.map>=0&&rt.previousMap>=0&&p.map!=rt.previousMap)||(p.healthPercent==0&&!rt.wasZero);
 if(contextChanged){rt.previewPresets.clear();rt.controllers.clear();}
 const bool weaponChanged=p.weapon>=0&&rt.previousWeapon>=0&&p.weapon!=rt.previousWeapon;
 if(contextChanged)rt.latched.clear();
 rt.previousEntity=p.entity;
 if(p.map>=0)rt.previousMap=p.map;
 if(p.weapon>=0)rt.previousWeapon=p.weapon;
 if(p.healthPercent>=0)rt.wasZero=p.healthPercent==0;
 if(!TransformAutomation(switches?*switches:d)||!p.entity){rt.previewPresets.clear();rt.latched.clear();rt.controllers.clear();rt.signatures.clear();return;}
 std::set<uint64_t> stockGroups;
 for(auto& group:d.groups)if(group.MeshScoped())stockGroups.insert(group.id);
 std::vector<const TransformRule*> ordered;std::set<uint64_t> ids;
 std::set<std::string> scopesWithCurrentWeapon;
 for(auto& r:d.transforms){
  if(scope&&r.scope!=*scope)continue;
  if(TransformCategory(r.condition.kind)<0&&r.condition.kind!=ConditionKind::OtherWeapons)continue;
  ids.insert(r.id);uint64_t sig=Signature(r);auto it=rt.signatures.find(r.id);if(it==rt.signatures.end()||it->second!=sig||(weaponChanged&&r.condition.kind!=ConditionKind::Custom))rt.latched.erase(r.id);rt.signatures[r.id]=sig;
  if(!EnabledRule(d,r)){rt.latched.erase(r.id);continue;}
  if(p.weapon>=0&&TransformWeapon(r.condition.kind)==p.weapon&&(r.condition.weapon<0||r.condition.weapon==p.weapon)&&
     std::any_of(r.targets.begin(),r.targets.end(),[](const auto& target){return target.preset&&!target.stockBase;}))
   scopesWithCurrentWeapon.insert(r.scope);
  ordered.push_back(&r);
 }
 std::erase_if(rt.latched,[&](auto id){return !ids.count(id);});std::erase_if(rt.signatures,[&](auto& item){return !ids.count(item.first);});
 auto priority=[&](const TransformRule& r){auto it=d.transformModes.find(r.scope);int category=TransformCategory(r.condition.kind);int value=it!=d.transformModes.end()&&category>=0?it->second.priorities[category]*100+r.priority:r.priority;bool base=(r.condition.kind==ConditionKind::ChargeBlade||r.condition.kind==ConditionKind::SwitchAxe)&&r.condition.state<2;return value*2+(base?1:0);};
 std::stable_sort(ordered.begin(),ordered.end(),[&](auto* a,auto* b){
  const bool fallbackA=a->condition.kind==ConditionKind::OtherWeapons,fallbackB=b->condition.kind==ConditionKind::OtherWeapons;
  if(fallbackA!=fallbackB)return !fallbackA;
  // At a tie, let the user's explicit custom override precede an imported
  // row. Imported rows with equal numbers still retain numeric INI order.
  const int pa=priority(*a),pb=priority(*b);
  if(pa==pb)return (a->controllerId>=0)<(b->controllerId>=0);
  return pa<pb;
 });
 // At equal priority retain category positions. Only rearrange conditions
 // competing in the same category of the same equipment.
 for(size_t first=0;first<ordered.size();){
  size_t end=first+1;
  while(end<ordered.size()&&priority(*ordered[first])==priority(*ordered[end])&&
        (ordered[first]->condition.kind==ConditionKind::OtherWeapons)==
        (ordered[end]->condition.kind==ConditionKind::OtherWeapons))++end;
  std::map<std::pair<std::string,ConditionKind>,std::vector<size_t>> buckets;
  for(size_t i=first;i<end;++i){
   auto kind=ordered[i]->condition.kind;
   if(kind==ConditionKind::Health||kind==ConditionKind::LongSword)
    buckets[{ordered[i]->scope,kind}].push_back(i);
  }
  for(const auto& [key,positions]:buckets){
   if(positions.size()<2)continue;
   std::vector<const TransformRule*> rules;
   for(auto i:positions)rules.push_back(ordered[i]);
   std::stable_sort(rules.begin(),rules.end(),[](auto* a,auto* b){
    auto& x=a->condition;auto& y=b->condition;
    if(x.kind==ConditionKind::LongSword)return x.state<4&&y.state>=4;
    if(x.healthMax!=y.healthMax)return x.healthMax<y.healthMax;
    return x.healthMin>y.healthMin;
   });
   for(size_t j=0;j<positions.size();++j)ordered[positions[j]]=rules[j];
  }
  first=end;
 }
 const auto controllers=ControllerWinners(ordered,rt,p);
 for(auto* rule:ordered){
  bool matched=rule->controllerId>=0?
      controllers.at(rule->targets.front().group).winner==rule->id:Matches(rule->condition,p);
  if(rule->controllerId<0&&rule->condition.latch&&!p.savePreview){
   if(!(p.healthPercent>=0&&p.healthPercent<=100))continue;
   if(matched&&p.healthPercent>0)rt.latched.insert(rule->id);
   matched=matched||(rt.latched.contains(rule->id)&&p.healthPercent>0&&
                     (rule->condition.weapon<0||rule->condition.weapon==p.weapon));
  }
  if(!matched)continue;
  if(rule->condition.kind==ConditionKind::OtherWeapons){
   if(scopesWithCurrentWeapon.contains(rule->scope))continue;
   rt.matchingOtherWeapons.insert(rule->id);
  }
  bool wonStockGroup=false;
  const TransformTarget* base=nullptr;
  for(auto& target:rule->targets)if(target.preset){
   if(target.stockBase){base=&target;continue;}
   if(rt.activePresets.try_emplace(target.group,TransformWinner{rule->id,target.preset}).second)
    wonStockGroup|=stockGroups.contains(target.group);
  }
  // A shared base follows its motion group without claiming the main preset slot.
  if(base&&wonStockGroup)rt.activeStockBases.emplace(base->group,base->preset);
 }
 // Keep calculating the automatic winner while the player previews a preset.
 std::erase_if(rt.previewPresets,[&](const auto& entry){
  const auto& [group,preview]=entry;
  const auto winner=Winner(rt,group);
  if(winner!=preview.initialWinner)return true;
  return !winner.rule&&std::none_of(ordered.begin(),ordered.end(),[&](auto* rule){return DrivesGroup(*rule,group);});
 });
 for(auto& [group,winner]:rt.activePresets)if(!rt.previewPresets.contains(group))rt.activeRules.insert(winner.rule);
}
PlayerSnapshot SavePreviewPlayerSnapshot(uintptr_t entity,int weapon){
 PlayerSnapshot player;
 if(!entity)return player;
 player.entity=entity;
 player.savePreview=true;
 player.weapon=weapon>=0&&weapon<=13?weapon:-1;
 player.spirit=player.demon=player.archdemon=player.extracts=0;
 player.extractTimers.fill(0);
 player.bowCharge=1;
 player.hammerCharge=player.chargeBladeMode=player.chargeBladeBuffs=0;
 player.switchAxeMode=player.switchAxePowered=player.switchAxeAmped=0;
 player.healthPercent=100.f;
 return player;
}
void UpdateTransforms(){
 auto& s=Get();
 PlayerSnapshot player;
 if(s.outfit.ready&&s.outfit.savePreview&&!s.outfitChanging)
  player=SavePreviewPlayerSnapshot(s.outfit.entity,s.outfit.previewWeapon);
 else if(!s.trackingPlayer||(s.outfit.ready&&!s.outfitChanging))player=ReadPlayerSnapshot();
 EvaluateTransforms(s.data,s.transform,player);
}
void ResetTransforms(){auto& s=Get();s.transform={};s.transformEpoch++;}
uint64_t AddHealthNode(const std::string& scope){
 auto& s=Get();if(scope.empty()||scope.size()>128||s.data.transforms.size()>=2048)return 0;
 TransformRule r;r.id=s.data.nextId++;r.name="自定义血量";r.scope=scope;r.condition.kind=ConditionKind::Health;auto id=r.id;s.data.transforms.push_back(std::move(r));ResetTransforms();Changed("血量节点已添加");return id;
}
bool DeleteHealthNode(uint64_t id,const std::string& scope){
 auto& s=Get();auto it=std::find_if(s.data.transforms.begin(),s.data.transforms.end(),[&](auto& r){return r.id==id&&r.scope==scope&&r.condition.kind==ConditionKind::Health;});
 if(it==s.data.transforms.end())return false;s.data.transforms.erase(it);ResetTransforms();Changed("血量节点已删除");return true;
}
bool SelectDisplayedPreset(Group& group,uint64_t id){
 auto& s=Get();
 if(!CanEditScope(group.scope))return false;
 if(!TransformAutomation(s.data)||!s.transform.player.entity||
    std::none_of(s.data.transforms.begin(),s.data.transforms.end(),[&](const auto& rule){
     return rule.scope==group.scope&&DrivesGroup(rule,group.id)&&EnabledRule(s.data,rule);
    }))return ApplyPreset(group,id);
 auto preset=std::find_if(group.presets.begin(),group.presets.end(),[&](const auto& item){return item.id==id;});
 if(preset==group.presets.end())return false;
 const auto winner=Winner(s.transform,group.id);
 if(winner.preset==id)EndPresetPreview(group);
 else s.transform.previewPresets[group.id]={id,winner};
 return true;
}
void EndPresetPreview(const Group& g){Get().transform.previewPresets.erase(g.id);}
uint64_t PreviewPreset(const Group& g){
 auto& s=Get();
 if(!TransformAutomation(s.data))return 0;
 auto preview=s.transform.previewPresets.find(g.id);
 return preview==s.transform.previewPresets.end()?0:preview->second.preset;
}
uint64_t ActivePreset(const Group& g){
 auto& s=Get();
 return TransformAutomation(s.data)&&!PreviewPreset(g)?Winner(s.transform,g.id).preset:0;
}
const Rules& EffectiveRules(const Group& g,const TransformRuntime& rt){
 auto preview=rt.previewPresets.find(g.id);
 const auto id=preview!=rt.previewPresets.end()?preview->second.preset:Winner(rt,g.id).preset;
 if(id)for(auto& preset:g.presets)if(preset.id==id)return preset.rules;
 return g.working;
}
const Rules& EffectiveRules(const Group& g){
 auto& s=Get();
 return TransformAutomation(s.data)?EffectiveRules(g,s.transform):g.working;
}
bool StockBaseHidden(const Group& g,const TransformRuntime& rt,const std::string& path,uint32_t mesh,uint32_t material,uint16_t groupId){
 if(!g.main||groupId!=0||rt.activePresets.contains(g.id)||rt.previewPresets.contains(g.id))return false;
 auto active=rt.activeStockBases.find(g.id);
 if(active==rt.activeStockBases.end()||g.selected)return false;
 const Target target{path,mesh,true};
 if(g.working.shown.contains(target))return false;
 for(auto& preset:g.presets)if(preset.id==active->second&&preset.stockMotionBase)
  return RuleHidden(preset.rules,path,mesh,material);
 return false;
}
}
