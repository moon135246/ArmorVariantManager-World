#pragma once
#include "CustomCondition.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <array>
namespace worlddiff::app {
enum class ConditionKind : int { WeaponState, LongSword, DualBlades, InsectGlaive, Enhanced, Health, WeaponType, ActionLmt, BowCharge, HammerCharge, ChargeBlade, SwitchAxe, OtherWeapons, Custom, Count };
inline constexpr int kCustomCategory=9,kTransformCategories=kCustomCategory+1;
struct Condition {
 bool operator==(const Condition&)const=default;
 ConditionKind kind=ConditionKind::WeaponState;
 int state=0,weapon=-1,minimum=0,maximum=65535;
 float healthMin=0,healthMax=50;
 bool lowerOpen=false,latch=false;
 CustomExpression expression;
};
struct TransformTarget {
 bool operator==(const TransformTarget&)const=default;
 uint64_t group=0,preset=0;bool stockBase=false;
};
struct TransformRule {
 bool operator==(const TransformRule&)const=default;
 uint64_t id=0;std::string name,scope;bool enabled=true;int priority=1;
 Condition condition;std::vector<TransformTarget> targets;
 int controllerId=-1; // -1 for independent rules. Imported rows share a first-match decision per mesh group.
};
struct PlayerSnapshot {
 uintptr_t entity=0;
 int weapon=-1,lmt=-1,spirit=-1,demon=-1,archdemon=-1,map=-1;
 float health=-1,maxHealth=-1,healthPercent=-1;
 int extracts=-1;std::array<float,3> extractTimers{{-1,-1,-1}};
 int bowCharge=-1,hammerCharge=-1,chargeBladeMode=-1,switchAxeMode=-1;
 int chargeBladeBuffs=-1,switchAxePowered=-1,switchAxeAmped=-1;
 bool savePreview=false;
};
inline bool UsesWeaponState(const PlayerSnapshot& player,int weapon){
 return player.weapon==weapon||(player.savePreview&&player.weapon<0);
}
struct TransformMode {
 bool operator==(const TransformMode&)const=default;
 bool enabled=false,parallel=false;int selected=0;
 std::array<bool,kTransformCategories> categories{{true}};
 std::array<int,kTransformCategories> priorities{{1,2,3,4,5,6,7,8,9,10}};
};
struct TransformSlot {std::string name;Condition condition;};
struct TransformWinner {
 uint64_t rule=0,preset=0;
 bool operator==(const TransformWinner&) const = default;
};
struct TransformPreview {uint64_t preset=0;TransformWinner initialWinner;};
struct TransformRuntime {
 PlayerSnapshot player;
 std::map<uint64_t,TransformWinner> activePresets;
 std::map<uint64_t,TransformPreview> previewPresets;
 std::map<uint64_t,uint64_t> activeStockBases;
 std::set<uint64_t> activeRules,matchingOtherWeapons,latched;
 std::map<uint64_t,uint64_t> signatures;
 struct ControllerLatch {uint64_t signature=0,winner=0;};
 std::map<uint64_t,ControllerLatch> controllers;
 uintptr_t previousEntity=0;int previousMap=-1,previousWeapon=-1;
 bool wasZero=false;
};
struct Document;struct Group;struct Rules;
const char* ConditionName(ConditionKind);
const char* WeaponName(int);
std::string DescribeCondition(const Condition&);
bool ValidCondition(const Condition&);
bool Matches(const Condition&,const PlayerSnapshot&);
bool ValidateTransform(const TransformRule&,const Document&,std::string* reason=nullptr);
int TransformCategory(ConditionKind);
int TransformWeapon(ConditionKind);
bool UsesWeaponTransformMode(const TransformMode&);
TransformSlot OtherWeaponsSlot();
const char* TransformCategoryName(int);
std::vector<TransformSlot> TransformSlots(int);
bool SameCondition(const Condition&,const Condition&);
TransformMode& EnsureTransformMode(Document&,const std::string&);
void InferTransformModes(Document&);
int ExtractMask(const std::array<float,3>&);
int ExtractCount(int);
int TimerState(float seconds);
const char* BowChargeName(int legacyLevel);
int ChargeBladeState(const PlayerSnapshot&);
int SwitchAxeState(const PlayerSnapshot&);
uint64_t AddHealthNode(const std::string& scope);
bool DeleteHealthNode(uint64_t id,const std::string& scope);
void UpgradeTransformDocument(Document&,unsigned version);
void MigrateOtherWeapons(Document&);
PlayerSnapshot ReadPlayerSnapshot();
PlayerSnapshot SavePreviewPlayerSnapshot(uintptr_t entity,int weapon);
void EvaluateTransforms(const Document&,TransformRuntime&,const PlayerSnapshot&,
                        const Document* switches=nullptr,const std::string* scope=nullptr);
void UpdateTransforms();
void ResetTransforms();
const Rules& EffectiveRules(const Group&);
const Rules& EffectiveRules(const Group&,const TransformRuntime&);
bool SelectDisplayedPreset(Group&,uint64_t preset);
void EndPresetPreview(const Group&);
uint64_t PreviewPreset(const Group&);
bool StockBaseHidden(const Group&,const TransformRuntime&,const std::string& path,uint32_t mesh,uint32_t material,uint16_t groupId);
uint64_t ActivePreset(const Group&);
}
