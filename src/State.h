#pragma once
#include "Protocol.h"
#include "UiTheme.h"
#include "DissolveStyle.h"
#include "ModelCatalog.h"
#include "Transform.h"
#include "StockMotion.h"
#include <filesystem>
#include <future>
#include <map>
#include <mutex>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include <iosfwd>
namespace worlddiff::app {
struct Target {
 std::string model; uint32_t value=0; bool mesh=false;
 bool operator<(const Target& b)const{return std::tie(model,mesh,value)<std::tie(b.model,b.mesh,b.value);}
 bool operator==(const Target& b)const{return model==b.model&&value==b.value&&mesh==b.mesh;}
};
// Personal UI preference. Keep the label stable across locales and releases.
struct ShapeScale {const char* label;float low,high;};
inline constexpr ShapeScale shapeScales[]={{"0~1",0,1},{"-1~2",-1,2},{"-10~10",-10,10}};
// Persist only logical identities. WSK target/key IDs are valid for one mount.
struct ShapeId {
 uint32_t part{};
 std::string path,signature,name;
 bool absolute{};
 auto operator<=>(const ShapeId&)const=default;
};
// Only strip a trailing numeric LOD tag. Dots, case and translated labels
// are not reliable evidence that two World channels have the same meaning.
inline std::string ShapeName(const std::string& raw){
 auto pos=raw.find_last_not_of("0123456789");
 if(pos!=std::string::npos&&pos>=4&&pos+1<raw.size()&&raw[pos-3]=='_'&&
    (raw[pos-2]=='L'||raw[pos-2]=='l')&&(raw[pos-1]=='O'||raw[pos-1]=='o')&&
    (raw[pos]=='D'||raw[pos]=='d'))return raw.substr(0,pos-3);
 return raw;
}
struct ShapeTransition {
 int mode=0,enter=900,exit=900,curve=1; // follow dissolve, instant, independent
 bool operator==(const ShapeTransition&)const=default;
};
struct ShapeOption {
 std::string preset,option; // empty option explicitly disables this group
 float strength=1;
 bool operator==(const ShapeOption&)const=default;
};
// These IDs are private to one equipment library. They never identify a live WSK key.
struct ShapeMember {
 ShapeId key;
 float base=0;
 bool operator==(const ShapeMember&)const=default;
 bool Linked()const{return key.part==5;}
 static ShapeId Link(const std::string& name){return {5,{},{},name,false};}
};
struct ShapeVariant {
 std::string name;
 // Absent inherits the member base. nullopt releases a channel. Zero is a real weight.
 std::map<uint64_t,std::optional<float>> weights;
 bool operator==(const ShapeVariant&)const=default;
};
struct ShapeSet {
 std::string name;
 std::map<uint64_t,ShapeMember> members;
 std::map<uint64_t,ShapeVariant> options;
 bool operator==(const ShapeSet&)const=default;
};
struct ShapeLibrary {
 uint64_t nextId=1;
 std::map<uint64_t,ShapeSet> sets; // stable creation order breaks ties
 bool operator==(const ShapeLibrary&)const=default;
};
struct ShapeChoice {
 uint64_t option=0; // explicit off, unlike an absent reference
 float strength=1;
 bool operator==(const ShapeChoice&)const=default;
};
struct ShapeRules {
 std::string preset;
 std::map<std::string,ShapeOption> groups;
 std::map<uint64_t,ShapeChoice> choices;
 // An outfit-wide relative value and any more specific mesh overrides.
 // Old SHKEY records remain exact bindings, even when their values differ.
 std::map<std::string,float> linked;
 std::map<ShapeId,float> values;
 ShapeTransition transition;
 bool operator==(const ShapeRules&)const=default;
 bool Empty()const{return preset.empty()&&groups.empty()&&choices.empty()&&linked.empty()&&values.empty()&&transition==ShapeTransition{};}
};
struct Rules {
 bool operator==(const Rules&)const=default;
 std::set<Target> hidden,shown;
 ShapeRules shapes;
};
struct MeshDisplay {
 bool operator==(const MeshDisplay&)const=default;
 uint64_t signature=0;uint32_t material=0;int order=-1;std::string note;
};
struct Preset {
 bool operator==(const Preset&)const=default;
 uint64_t id=0;std::string name;Rules rules;bool stockMotionBase=false;
};
struct PresetHotkey {
 bool operator==(const PresetHotkey&)const=default;
 uint64_t id=0;std::string name,scope;bool enabled=true;int key=0,modifiers=0;
 std::vector<TransformTarget> targets;
};
using ShapeMembers=std::set<ShapeId>;
// Relative channels are grouped by the same master as the slider. Absolute
// time tracks are independent even if several meshes call them "@time".
inline ShapeId ShapeChannelId(const ShapeId& key){
 return key.absolute?key:ShapeMember::Link(ShapeName(key.name));
}
struct Group {
 bool operator==(const Group&)const=default;
 uint64_t id=0;std::string name,scope;bool main=false,global=false;
 std::set<Target> members;Rules working;std::vector<Preset> presets;
 uint64_t selected=0,defaultPreset=0;
 MotionGroupKind motionKind=MotionGroupKind::None;
 int motionId=-1;
 std::map<std::string,uint64_t> meshStamps;
 ShapeMembers shapeMembers;
 bool MeshScoped() const{return motionKind!=MotionGroupKind::None;}
};
struct MeshBinding {
 bool operator==(const MeshBinding&)const=default;
 std::string model;
 uint32_t index=0,material=0,ordinal=0,vertices=0,indices=0,lod=0;
};
struct EquipmentHeight {
 bool enabled=false;
 int tenthsCm=0;
 bool operator==(const EquipmentHeight&) const = default;
};
struct Document {
 std::map<std::string,ShapeLibrary> shapeLibraries;
 std::map<std::string,EquipmentHeight> equipmentHeights;
 // Geometry for rules parked on a non-renderable model until a variant returns.
 std::vector<MeshBinding> inactiveMeshes;
 std::map<std::pair<std::string,uint32_t>,std::string> materialNames;
 UiTheme theme=UiTheme::ClassicWhite;
 bool worldDiffPriority=true;
 bool dissolveEnabled=true;
 int dissolveMs=900;
 dissolve::Style dissolveStyle=dissolve::DefaultStyle;
 bool enabled=true,autoDefault=true,autoOpen=false,autoFind=true,hideDragHint=false,transformsEnabled=true,showStartupNotice=true,hotkeysEnabled=false;int menuKey=0; // 0: default F9 or Home; otherwise one custom key.
 float scale=1.0f;
 uint64_t nextId=1;std::vector<Group> groups;
 std::map<std::string,std::string> bindings;
 std::vector<TransformRule> transforms;
 std::map<std::string,TransformMode> transformModes;
 std::map<Target,MeshDisplay> meshDisplay;
 std::vector<PresetHotkey> hotkeys;
};
struct OutfitSnapshot {
 uintptr_t entity=0;
 std::array<uintptr_t,5> contexts{},resources{};
 std::array<std::string,5> paths{}; // helm, body, arm, waist, legs
 bool ready=false;
 bool savePreview=false; // Current save-selection avatar; never serialized.
 int previewWeapon=-1;
};
using MemoryReader=bool(*)(uintptr_t,void*,size_t);
struct PlayerInstance {
 OutfitSnapshot outfit;uintptr_t record=0,token=0,container=0;bool local=false;
};
OutfitSnapshot InspectPlayerOutfit(uintptr_t entity,MemoryReader);
OutfitSnapshot InspectSceneOutfit(uintptr_t moduleBase,MemoryReader);
std::vector<PlayerInstance> InspectPlayers(uintptr_t moduleBase,const OutfitSnapshot& local,MemoryReader);
PlayerSnapshot InspectPlayerSnapshot(uintptr_t moduleBase,uintptr_t entity,MemoryReader,bool remote=false);
std::vector<PlayerInstance> ReadPlayers(const OutfitSnapshot& local);
PlayerSnapshot ReadActorSnapshot(uintptr_t entity,bool remote);
OutfitSnapshot ReadPlayerOutfit();
struct ModelTables {
 uintptr_t meshes=0,names=0;
 uint32_t count=0,materials=0;
 bool operator==(const ModelTables&)const=default;
};
struct AcceptedModel {
 std::shared_ptr<const Model> model;
 ModelTables tables;
 uint64_t stamp=0;
};
bool ReadModelTables(uintptr_t resource,ModelTables&);
bool ReadRuntimeModel(uintptr_t resource,const std::string& path,Model&,ModelTables* tables=nullptr);
bool InspectTextInputActive(uintptr_t moduleBase,MemoryReader);
bool GameTextInputActive();
uint64_t StableModelStamp(const Model&);
void BeginPeerSession();
bool AcceptedPeerModel(const std::string& scope,const Model& model);
bool ReadPeerProfile(const std::string& scope,const std::vector<const Model*>& models,Document&,std::string& revision);
inline constexpr size_t MaxPresetsPerGroup=2048;
struct ProfileWatch {
 std::filesystem::file_time_type modified{};
 uintmax_t size=0;
 DWORD verified=0;
 std::string pending;
};
struct ProfileConflict {
 std::string scope,reason;
 explicit operator bool()const{return !scope.empty();}
};
struct State {
 std::recursive_mutex mutex;Document data;std::vector<Model> models;
 std::map<std::string,DWORD> lastSeen;std::filesystem::path directory,gameRoot,configPath;
 SharedState* live=nullptr;bool dirty=false,loaded=false;DWORD dirtyAt=0;std::string notice;
 std::map<std::string,DWORD> profileAttempts;
 std::map<std::string,std::string> loadedFingerprints;
 std::map<std::string,std::shared_ptr<const Document>> profileSnapshots;
 std::map<std::string,std::string> acceptedProfiles; // source metadata for the accepted draft, including unworn parts
 std::map<std::string,ProfileWatch> profileWatches;
 std::map<std::string,std::string> sessionWorking; // scope -> last successful canonical save
 std::map<std::string,ProfileWatch> initialPeerProfiles; // read-only startup file revisions
 ProfileConflict conflict;
 std::string switchError;
 uint64_t documentRevision=1;
 DWORD retrySaveAt=0;
 bool retrySave=false;
 // Player-wide UI preferences, independent of equipment documents.
 int shapeScale=0;
 int panelWidth=0,panelHeight=0;
 bool panelSizeDirty=false;
 DWORD panelSizeChangedAt=0;
 bool migrating=false;
 bool trackingPlayer=false,storageReady=true,outfitChanging=false;
 OutfitSnapshot outfit,pendingOutfit;DWORD outfitSince=0;
 std::set<std::string> loadedScopes,blockedScopes,backedUpScopes;
 // Valid WDP for another model: edit a fresh draft, preserve disk until it changes.
 std::set<std::string> mismatchedScopes;
 std::map<std::string,std::string> profileStatus;
 std::array<AcceptedModel,5> acceptedModels;
 DWORD lastModelCheck=0;
 uint64_t outfitRevision=0;
 TransformRuntime transform;
 std::set<std::string> declinedStockMotion;
 bool stockMotionChoicesReady=true;
 uint64_t transformEpoch=0;size_t peerCount=0,matchedPeers=0;
 PresetHotkey hotkeyDraft; // Empty scope means the scheme list is open.
 // UI only. Remember the shared mode shown when requesting 1 GiB, including Auto (0).
 int uploadConfirmFrom=-1;
 bool captureHotkey=false;std::array<bool,256> previousKeys{};bool keysPrimed=false,keysAllowed=false;
};
State& Get();
void Initialize(SharedState*,const std::filesystem::path& pluginDir,const std::filesystem::path& gameRoot);
void Tick();
EquipmentHeight GetEquipmentHeight(const std::string& scope);
void SetEquipmentHeight(const std::string& scope,EquipmentHeight value);
EquipmentHeight WornEquipmentHeight(const OutfitSnapshot& outfit);
void Changed(const std::string& message={});
bool Save();bool Load();
std::string Normalize(std::string);
std::string Equip(const std::string& path);
Group* Find(uint64_t);
Group& Main(const std::string& scope);
Group* Owner(const std::string& model,uint32_t material);
bool InGroup(const Group&,const std::string& model,uint32_t material);
bool RuleHidden(const Rules&,const std::string& model,uint32_t mesh,uint32_t material);
bool Hidden(const std::string& model,uint32_t mesh,uint32_t material);
bool GlobalHidden(const std::string& model,uint32_t mesh,uint32_t material);
void SetVisible(Group&,const Target&,bool visible);
unsigned MotionProfileVersion(const Document&);
bool ValidShapeLibrary(const std::string&,const ShapeLibrary&);
bool SaveShapeLibrary(const std::string&,const ShapeLibrary&,bool unlink);
size_t ShapeReferences(const Document&,const std::string&,uint64_t set,uint64_t option=0);
const MeshDisplay* MeshView(const Model&,uint32_t index);
std::vector<const Mesh*> OrderedMeshes(const Model&,bool manual=true);
bool MoveMeshBefore(const Model&,uint32_t source,uint32_t before);
bool SetMeshNote(const Model&,uint32_t index,const std::string& note);
void ResetMeshOrder(const Model&);
ShapeMembers GroupShapeKeys(const Group& group);
bool HasLegacySelection(const Group& group);
bool SetGroupMembers(const std::string& scope,uint64_t& id,const std::string& name,bool global,
                     const std::set<Target>& materials,const ShapeMembers& keys);
void LimitShapeValues(ShapeRules& rules,const ShapeMembers& keys,bool exclude=false);
bool CreateGroup(const std::string& name,const std::string& scope,bool global,const std::set<Target>& members,uint64_t& id,bool allowShapeOnly=false);
bool DeleteGroup(uint64_t);
bool RenameGroup(uint64_t,const std::string&);
bool MoveGroupBefore(uint64_t source,uint64_t before=UINT64_MAX);
bool MovePresetBefore(Group&,uint64_t source,uint64_t before=UINT64_MAX);
bool SavePreset(Group&,const std::string&,bool overwrite=false);
bool ApplyPreset(Group&,uint64_t);
bool DeletePreset(Group&,uint64_t);
bool SetDefault(Group&,uint64_t);
// Modifiers: Ctrl=1, Shift=2, Alt=4. The Win key is never a preset modifier.
bool ValidMenuKey(int key);
bool IsMenuKey(int key,const Document&,int modifiers=0);
std::string MenuKeyName(const Document&);
bool SetMenuKey(int key);
bool ValidPresetKey(int key,int modifiers);
std::string PresetKeyName(int key,int modifiers);
bool ValidateHotkey(const PresetHotkey&,const Document&,bool requireTargets=false);
bool SetAutomationEnabled(bool hotkeys,bool enabled);
PresetHotkey* FindHotkey(uint64_t);
uint64_t CreateHotkey(const std::string& scope,const std::string& name);
uint64_t CommitHotkeyDraft();
bool SetHotkeyBinding(uint64_t,int key,int modifiers);
bool SetHotkeyTarget(uint64_t,size_t,TransformTarget);
bool DeleteHotkey(uint64_t);
bool RenameHotkey(uint64_t,const std::string&);
bool ApplyHotkey(uint64_t);
void CapturePresetKey(int key,int modifiers);
bool ProcessPresetKeys(const std::array<bool,256>& keys,bool allowRuntime,bool allowCapture,bool(*textInputActive)()=nullptr);
void Restore(Group&);void RestoreAll();
void Import102(const std::filesystem::path&);
struct ProfileCandidate {
 std::string file,name,fingerprint;size_t hits=0,total=0,parts=0;bool filenameMatch=false,backup=false;
 bool strong=false;double coverage=0;
 double materialCoverage=0;
 size_t currentMaterials=0,missingMaterials=0,addedMaterials=0,unknownMaterials=0;
 size_t controlled=0,resolved=0;
 std::vector<std::string> missingNames,addedNames;
};
std::vector<ProfileCandidate> FindProfiles(const std::string& scope);
bool AutoFindProfile(const std::string& scope,bool automatic=false);
std::future<std::vector<ProfileCandidate>> BeginProfileSearch(const std::string& scope);
bool ApplyProfile(const std::string& scope,const std::string& file,const std::string& expected={});
bool ApplyUniqueProfile(const std::string& scope,const std::vector<ProfileCandidate>& candidates,bool automatic=false);
std::vector<std::string> ListExportTemplates();
bool ExportProfile(const std::string& scope,const std::string& name={},std::string* existingFile=nullptr);
void TickProfiles();
void SaveProfiles();
bool ArchiveConflictDraft();
bool ResolveProfileConflict(bool acceptDisk);
void InitializeProfiles();
std::string ProfilePart(const std::string& model);
std::string Utf8(const std::wstring&);
std::filesystem::path PathUtf8(const std::string&);
void WriteDocument(std::ostream&,const Document&,bool equipment=false);
bool ReadDocument(std::istream&,Document&,bool startupDefaults=true);
void LoadLanguage();bool SetEnglish(bool enabled);
void LoadShapeScale();bool SetShapeScale(int tier);
bool SaveSettings();bool LoadSettings();bool MigrateStorage();
bool SaveEquipmentProfiles();
bool LoadEquipmentProfile(const std::string& scope);
bool RebindEquipmentProfile(const std::string& scope);
bool ReloadEquipmentProfile(const std::string& scope);
bool RestoreProfileBackup(const std::string& scope,const std::string& name);
std::vector<std::string> ProfileBackups(const std::string& scope);
void FollowPlayerOutfit(const OutfitSnapshot& snapshot);
bool IsCurrentModel(const std::string& path);
bool CanEditScope(const std::string& scope);
}
