#include "State.h"
#include "Language.h"
#include "ArmorNames.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <optional>
#include <cctype>
#include <charconv>
#include <chrono>
namespace worlddiff::app {
std::string Utf8(const std::wstring& text){if(text.empty())return {};int n=WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),nullptr,0,nullptr,nullptr);std::string r(n,' ');WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),r.data(),n,nullptr,nullptr);return r;}
std::filesystem::path PathUtf8(const std::string& text){int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),nullptr,0);if(n<=0)return {};std::wstring r(n,L' ');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),(int)text.size(),r.data(),n);return r;}
std::string ProfilePart(const std::string& p){auto start=p.find("_equip\\");if(start==std::string::npos)return {};start=p.find('\\',start+7);if(start==std::string::npos)return {};auto end=p.find('\\',++start);return p.substr(start,end-start);}
namespace {
struct File {std::map<uint32_t,std::string> materialNames;std::string source;Document document;std::set<uint32_t> materials;std::vector<MeshBinding> meshes;std::map<std::string,uint64_t> stamps;std::string fingerprint;bool catalogFallback=false;};
bool InactiveModel(const std::string& path){return path.starts_with("?variant/")||path.starts_with("?variant\\");}
bool HasConfiguration(const std::string& scope){if(Get().data.shapeLibraries.contains(scope)||Get().data.equipmentHeights.contains(scope))return true;for(auto& [t,v]:Get().data.meshDisplay)if(Equip(t.model)==scope)return true;for(auto& r:Get().data.transforms)if(r.scope==scope)return true;for(auto& h:Get().data.hotkeys)if(h.scope==scope)return true;if(auto it=Get().data.transformModes.find(scope);it!=Get().data.transformModes.end()&&it->second.enabled)return true;for(auto& g:Get().data.groups)if(g.scope==scope&&(!g.main||!g.presets.empty()||!g.working.shapes.Empty()||!g.working.hidden.empty()||!g.working.shown.empty()))return true;return false;}
std::string Lower(std::string x){for(auto& c:x)if(c>='A'&&c<='Z')c+=32;return x;}
std::string Fingerprint(const std::string& x){uint64_t h=1469598103934665603ull;for(unsigned char c:x)h=(h^c)*1099511628211ull;return std::to_string(h);}
bool SafeFile(const std::string& file){if(file.empty()||file.size()>220||file.find_first_of("<>:\"/\\|?*\r\n")!=std::string::npos||file.back()=='.'||file.back()==' ')return false;auto p=PathUtf8(file);auto stem=Lower(Utf8(p.stem().wstring()));if(stem=="con"||stem=="prn"||stem=="aux"||stem=="nul"||(stem.size()==4&&(stem.substr(0,3)=="com"||stem.substr(0,3)=="lpt")&&stem[3]>='1'&&stem[3]<='9'))return false;return !p.empty()&&Lower(Utf8(p.extension().wstring()))==".wdp";}
bool EquipmentId(const std::string& scope){if(scope.size()!=10||scope.substr(0,2)!="pl"||scope[5]!='_')return false;for(size_t i=2;i<scope.size();i++)if(i!=5&&(scope[i]<'0'||scope[i]>'9'))return false;return true;}
std::filesystem::path Folder(){return Get().directory/L"Presets";}
std::filesystem::path Templates(){return Get().directory/L"Templates";}
uint64_t ModelStamp(const Model& model){
 // +0x18 becomes a runtime vertex-layout handle; +0x2A and +0x48 are mutable.
 // Only fields verified equal between disk MOD3 and live tables identify an asset.
 std::ostringstream text;for(auto& m:model.materials)text<<std::quoted(m.name)<<' '<<m.hash<<'\n';for(auto& m:model.meshes)text<<m.index<<' '<<m.materialId<<' '<<m.groupId<<' '<<m.vertexCount<<' '<<m.indexCount<<' '<<m.lod<<'\n';return std::stoull(Fingerprint(text.str()));
}
// An unchanged mesh-to-material table can use the original targets directly.
// Keep the full runtime stamp for draw safety and as a fast path for old WDPs.
bool SameMaterialLayout(const File& file,const Model& model,Model* historical=nullptr){
 const auto path=Normalize(model.relativePath);
 if(file.catalogFallback||model.meshes.empty())return false;
 std::map<uint32_t,const MeshBinding*> saved;
 for(const auto& b:file.meshes)if(b.model==path&&!saved.emplace(b.index,&b).second)return false;
 if(saved.size()!=model.meshes.size())return false;
 if(historical)*historical=model;
 for(size_t i=0;i<model.meshes.size();++i){
  const auto& mesh=model.meshes[i];
  const auto it=saved.find(mesh.index);
  if(it==saved.end()||mesh.materialId>=model.materials.size())return false;
  const auto& row=*it->second;
  const auto& material=model.materials[mesh.materialId];
  if(row.material!=material.hash)return false;
  auto name=file.materialNames.find(row.material);
  if(name!=file.materialNames.end()&&name->second!=material.name)return false;
  if(historical){
   // Old generated groups stored Group IDs only inside the full stamp.
   // Recreate it with the original counts to verify that the IDs still agree.
   if(row.vertices>UINT16_MAX||row.lod>UINT16_MAX)return false;
   auto& prior=historical->meshes[i];
   prior.vertexCount=uint16_t(row.vertices);prior.indexCount=row.indices;prior.lod=uint16_t(row.lod);
  }
  saved.erase(it);
 }
 return true;
}
bool MatchesModel(const File& file,const Model& model){
 auto stamp=file.stamps.find(Normalize(model.relativePath));
 return (stamp!=file.stamps.end()&&stamp->second==ModelStamp(model))||SameMaterialLayout(file,model);
}
void AddModel(File& file,const Model& model){
 std::map<uint32_t,uint32_t> ordinals;
 auto ordered=model.meshes;std::sort(ordered.begin(),ordered.end(),[](auto& a,auto& b){return a.index<b.index;});
 for(auto& m:ordered){if(m.materialId>=model.materials.size())continue;auto hash=model.materials[m.materialId].hash;file.materialNames[hash]=model.materials[m.materialId].name;file.materials.insert(hash);file.meshes.push_back({Normalize(model.relativePath),m.index,hash,ordinals[hash]++,m.vertexCount,m.indexCount,m.lod});}
}
bool ReadStockMotion(std::istringstream& row,StockMotionPresets& presets){
 std::string path;
 StockMotionPreset preset;
 size_t count=0;
 if(!(row>>std::quoted(path)>>preset.stamp>>preset.enabled>>count)||path.empty()||path.size()>255||
    path!=Normalize(path)||!preset.stamp||!count||count>65536)return false;
 for(size_t i=0;i<count;i++){
  uint32_t index=0;
  uint16_t group=0;
  if(!(row>>index>>group)||index>=65536||(group!=30&&group!=31)||!preset.meshes.emplace(index,group).second)return false;
 }
 std::string extra;
 return !(row>>extra)&&presets.emplace(std::move(path),std::move(preset)).second;
}
constexpr size_t MaxProfileBytes=8u*1024u*1024u;
bool ParseProfile(const std::string& raw,File& file,bool allowCatalogFallback,bool startupDefaults=true){
 if(raw.empty()||raw.size()>MaxProfileBytes)return false;
 file={};file.fingerprint=Fingerprint(raw);
 std::istringstream in(raw);std::string first;unsigned version=0;in>>first>>version;StockMotionPresets legacyMotion;
 if(first=="WorldDiffProfile"&&(version==104||version==107||version==108||version==109||version==110||version==115||version==117||version==122||version==128||version==140||version==141||version==142||version==143||version==144||version==149||version==150||version==151)){std::string line;std::getline(in,line);size_t count=0;bool doc=false;std::optional<EquipmentHeight> storedHeight;while(std::getline(in,line)){if(++count>100000)return false;std::istringstream row(line);std::string tag;row>>tag;if(tag=="SOURCE")row>>std::quoted(file.source);else if(tag=="MOTION"&&version==141){
  if(!ReadStockMotion(row,legacyMotion))return false;
  continue;
 }else if(tag=="HEIGHT"&&version>=140){
  EquipmentHeight height;
  if(file.source.empty()||!(row>>height.enabled>>height.tenthsCm)||height.tenthsCm< -100||height.tenthsCm>500||storedHeight.has_value())return false;
  std::string extra;if(row>>extra)return false;storedHeight=height;
  continue;
 }else if(tag=="STAMP"&&version>=117){std::string stampPath;uint64_t stamp=0;row>>std::quoted(stampPath)>>stamp;stampPath=Normalize(stampPath);if(stampPath.size()>255||!stamp||file.stamps.count(stampPath))return false;file.stamps[stampPath]=stamp;}else if(tag=="MAT"){std::string part,name;uint32_t hash=0;row>>std::quoted(part)>>hash>>std::quoted(name);if(name.size()>127||MaterialNameHash(name)!=hash)return false;if(file.materialNames.count(hash)&&file.materialNames.at(hash)!=name)return false;file.materialNames[hash]=name;file.materials.insert(hash);}else if(tag=="MESH"){MeshBinding m;row>>std::quoted(m.model)>>m.index>>m.material>>m.ordinal>>m.vertices>>m.indices>>m.lod;m.model=Normalize(m.model);if(m.model.size()>255||m.index>=65536)return false;file.meshes.push_back(m);}else if(tag=="DOCUMENT"){doc=ReadDocument(in,file.document,startupDefaults);break;}else if(!tag.empty())return false;if(row.fail())return false;}if(!doc||(version==140&&!storedHeight))return false;if(storedHeight)file.document.equipmentHeights[file.source]=*storedHeight;}
 else{std::istringstream legacy(raw);if(!ReadDocument(legacy,file.document,startupDefaults))return false;if(file.document.groups.empty())return false;file.source=file.document.groups.front().scope;}
 if(!EquipmentId(file.source))return false;
 if(version<151)for(auto& g:file.document.groups)if(!g.shapeMembers.empty())return false;
 for(auto& [scope,lib]:file.document.shapeLibraries)if(scope!=file.source||version<150)return false;
 if(std::count_if(file.document.groups.begin(),file.document.groups.end(),[](auto& g){return g.main;})!=1)return false;
 for(auto& g:file.document.groups){if(g.scope!=file.source)return false;auto collect=[&](const Rules& r){for(auto* set:{&r.hidden,&r.shown})for(auto& t:*set)if(!t.mesh)file.materials.insert(t.value);};for(auto& t:g.members)if(!t.mesh)file.materials.insert(t.value);collect(g.working);for(auto& p:g.presets)collect(p.rules);}
 std::set<Target> owners;for(auto& g:file.document.groups)if(!g.main&&!g.global&&!g.MeshScoped())for(auto& t:g.members)if(!owners.insert(t).second)return false;
 for(auto& r:file.document.transforms)if(r.scope!=file.source)return false;for(auto& h:file.document.hotkeys)if(h.scope!=file.source)return false;for(auto& [scope,mode]:file.document.transformModes)if(scope!=file.source)return false;
 for(auto& [target,view]:file.document.meshDisplay)if(Equip(target.model)!=file.source)return false;
 for(auto& [model,preset]:legacyMotion)if(Equip(model)!=file.source)return false;
 if(!legacyMotion.empty()&&!BuildStockMotionGroup(file.document,file.source,MotionGroupKind::SheatheDraw,legacyMotion))return false;
 for(auto& [model,stamp]:file.stamps)if(Equip(model)!=file.source)return false;
 for(auto& mesh:file.meshes){if(Equip(mesh.model)!=file.source)return false;file.materials.insert(mesh.material);if(InactiveModel(mesh.model))file.document.inactiveMeshes.push_back(mesh);}
 if(allowCatalogFallback&&file.meshes.empty()){file.catalogFallback=true;for(auto& m:Get().models)if(m.equip==file.source)AddModel(file,m);}
 for(auto& [hash,name]:file.materialNames)file.document.materialNames[{file.source,hash}]=name;
 return true;
}
bool ReadProfileBytes(const std::filesystem::path& path,std::string& raw){
 std::error_code ec;
 const auto size=std::filesystem::file_size(path,ec);
 if(ec||!size||size>MaxProfileBytes)return false;
 std::ifstream in(path,std::ios::binary);
 if(!in)return false;
 raw.resize(static_cast<size_t>(size));
 return in.read(raw.data(),static_cast<std::streamsize>(size))&&in.peek()==EOF&&!in.bad();
}
bool ReadFile(const std::filesystem::path& path,File& file,bool allowCatalogFallback=true){
 std::string raw;
 return ReadProfileBytes(path,raw)&&ParseProfile(raw,file,allowCatalogFallback);
}
std::vector<const Model*> CurrentModels(const std::string& scope,bool liveOnly){
 auto& s=Get();std::vector<const Model*> out;for(auto& m:s.models)if(m.equip==scope&&(!liveOnly||IsCurrentModel(m.relativePath)))out.push_back(&m);return out;
}
std::set<uint32_t> CurrentMaterials(const std::string& scope){std::set<uint32_t> hashes;for(auto* m:CurrentModels(scope,true))for(auto& mesh:m->meshes)if(mesh.materialId<m->materials.size())hashes.insert(m->materials[mesh.materialId].hash);return hashes;}
#include "VariantMapping.inl"
bool ReadText(const std::filesystem::path& path,std::string& text);
bool AtomicText(const std::filesystem::path& file,const std::string& data,bool replace=true,const std::string* expected=nullptr){
 std::error_code ec;
 std::filesystem::create_directories(file.parent_path(),ec);
 if(ec)return false;
 auto temp=file;temp+=L".tmp";
 std::ofstream out(temp,std::ios::binary|std::ios::trunc);
 if(!out)return false;
 out.write(data.data(),static_cast<std::streamsize>(data.size()));
 out.close();
 bool ok=bool(out);
 if(ok&&expected){
  std::string current;
  ok=ReadText(file,current)&&current==*expected;
 }
 if(ok&&MoveFileExW(temp.c_str(),file.c_str(),(replace?MOVEFILE_REPLACE_EXISTING:0)|MOVEFILE_WRITE_THROUGH))return true;
 std::filesystem::remove(temp,ec);
 return false;
}
bool ReadText(const std::filesystem::path& path,std::string& text){std::error_code ec;if(!std::filesystem::exists(path,ec))return !ec;auto size=std::filesystem::file_size(path,ec);if(ec||size>16*1024*1024)return false;std::ifstream in(path,std::ios::binary);if(!in)return false;text.assign((std::istreambuf_iterator<char>(in)),{});return !in.bad();}
std::filesystem::path BackupFolder(const std::string& key){return Get().directory/L"Backups"/PathUtf8(key);}
bool Backup(const std::string& key,const std::string& text,const char* reason,bool deduplicate=true){
 if(text.empty())return true;auto folder=BackupFolder(key);std::error_code ec;std::filesystem::create_directories(folder,ec);if(ec)return false;
 auto stamp=Fingerprint(text);if(deduplicate)for(std::filesystem::directory_iterator it(folder,ec),end;it!=end&&!ec;it.increment(ec)){if(!it->is_regular_file(ec)||it->path().extension()!=L".wdp")continue;std::string old;if(!ReadText(it->path(),old))return false;if(old==text)return true;}if(ec)return false;
 SYSTEMTIME time{};GetSystemTime(&time);char prefix[64];sprintf_s(prefix,"%04u%02u%02u-%02u%02u%02u%03uZ-",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds);
 return AtomicText(folder/PathUtf8(std::string(prefix)+reason+"-"+stamp+".wdp"),text);
}
void TrimBackups(const std::string& key){
 std::error_code ec;auto folder=BackupFolder(key);std::vector<std::filesystem::directory_entry> files;if(!std::filesystem::exists(folder,ec))return;
 for(std::filesystem::directory_iterator it(folder,ec),end;it!=end&&!ec;it.increment(ec))if(it->is_regular_file(ec)&&it->path().extension()==L".wdp")files.push_back(*it);if(ec)return;
 std::sort(files.begin(),files.end(),[](auto& a,auto& b){std::error_code ae,be;auto at=a.last_write_time(ae),bt=b.last_write_time(be);return at!=bt?at>bt:a.path()>b.path();});
 for(size_t i=5;i<files.size();i++)std::filesystem::remove(files[i].path(),ec);
}
void EraseScope(const std::string& scope){auto& s=Get();s.mismatchedScopes.erase(scope);s.data.shapeLibraries.erase(scope);s.data.equipmentHeights.erase(scope);std::erase_if(s.data.inactiveMeshes,[&](auto& m){return Equip(m.model)==scope;});std::erase_if(s.data.materialNames,[&](auto& entry){return entry.first.first==scope;});std::erase_if(s.data.groups,[&](auto& g){return g.scope==scope;});std::erase_if(s.data.transforms,[&](auto& r){return r.scope==scope;});std::erase_if(s.data.hotkeys,[&](auto& h){return h.scope==scope;});if(s.hotkeyDraft.scope==scope)s.hotkeyDraft={};s.captureHotkey=false;s.keysAllowed=false;std::erase_if(s.data.meshDisplay,[&](auto& item){return Equip(item.first.model)==scope;});s.data.transformModes.erase(scope);s.data.bindings.erase(scope);}
void InstallDocument(const std::string& scope,Document doc){
 auto& s=Get();EraseScope(scope);s.data.shapeLibraries.merge(doc.shapeLibraries);s.data.equipmentHeights.insert(doc.equipmentHeights.begin(),doc.equipmentHeights.end());s.data.materialNames.insert(doc.materialNames.begin(),doc.materialNames.end());s.data.inactiveMeshes.insert(s.data.inactiveMeshes.end(),doc.inactiveMeshes.begin(),doc.inactiveMeshes.end());std::set<uint64_t> used;for(auto& g:s.data.groups){used.insert(g.id);for(auto& p:g.presets)used.insert(p.id);}for(auto& r:s.data.transforms)used.insert(r.id);for(auto& h:s.data.hotkeys)used.insert(h.id);
 s.data.nextId=std::max(s.data.nextId,doc.nextId);auto unique=[&](uint64_t old){if(!used.insert(old).second){while(used.count(s.data.nextId))s.data.nextId++;old=s.data.nextId++;used.insert(old);}return old;};
 std::map<uint64_t,uint64_t> groups;std::map<std::pair<uint64_t,uint64_t>,uint64_t> presets;
 for(auto& g:doc.groups){auto old=g.id;g.id=unique(old);groups[old]=g.id;for(auto& p:g.presets){auto previous=p.id;p.id=unique(previous);presets[{old,previous}]=p.id;if(g.selected==previous)g.selected=p.id;if(g.defaultPreset==previous)g.defaultPreset=p.id;}s.data.groups.push_back(std::move(g));}
 for(auto& r:doc.transforms){r.id=unique(r.id);for(auto& t:r.targets){auto old=t.group;t.group=groups.at(old);if(t.preset)t.preset=presets.at({old,t.preset});}s.data.transforms.push_back(std::move(r));}
 for(auto& h:doc.hotkeys){h.id=unique(h.id);for(auto& t:h.targets){auto old=t.group;t.group=groups.at(old);if(t.preset)t.preset=presets.at({old,t.preset});}s.data.hotkeys.push_back(std::move(h));}
 for(auto& [t,v]:doc.meshDisplay)s.data.meshDisplay[t]=v;for(auto& [name,mode]:doc.transformModes)s.data.transformModes[name]=mode;
 Main(scope);s.data.bindings[scope]=scope+".wdp";s.loadedScopes.insert(scope);s.blockedScopes.erase(scope);ResetTransforms();
}
}
// Compare only stored fields. Model identity, live pose, UI settings and
// files on disk are not edits. Keep an immutable baseline for rollback too.
static std::shared_ptr<const Document> ProfileSnapshot(const std::string& scope){
 const auto& d=Get().data;
 auto saved=std::make_shared<Document>();
 if(auto it=d.shapeLibraries.find(scope);it!=d.shapeLibraries.end())saved->shapeLibraries.insert(*it);
 for(const auto& g:d.groups)if(g.scope==scope)saved->groups.push_back(g);
 for(const auto& h:d.hotkeys)if(h.scope==scope)saved->hotkeys.push_back(h);
 for(const auto& r:d.transforms)if(r.scope==scope)saved->transforms.push_back(r);
 for(const auto& item:d.meshDisplay)if(Equip(item.first.model)==scope)saved->meshDisplay.insert(item);
 if(d.transformModes.contains(scope))saved->transformModes[scope]=d.transformModes.at(scope);
 if(d.equipmentHeights.contains(scope))saved->equipmentHeights[scope]=d.equipmentHeights.at(scope);
 for(const auto& h:saved->hotkeys)saved->nextId=std::max(saved->nextId,h.id+1);
 for(const auto& r:saved->transforms)saved->nextId=std::max(saved->nextId,r.id+1);
 for(const auto& g:saved->groups){
  saved->nextId=std::max(saved->nextId,g.id+1);
  for(const auto& p:g.presets)saved->nextId=std::max(saved->nextId,p.id+1);
 }
 return saved;
}
static std::string ProfileText(const std::string& scope,bool freshIdentity=false){
 auto& s=Get();
 freshIdentity=freshIdentity||s.mismatchedScopes.contains(scope);
 const auto snapshot=ProfileSnapshot(scope);
 const auto& part=*snapshot;
 if(part.groups.empty())return {};
 std::set<Target> referenced;
 for(auto& g:part.groups){
  referenced.insert(g.members.begin(),g.members.end());
  auto collect=[&](const Rules& r){referenced.insert(r.hidden.begin(),r.hidden.end());referenced.insert(r.shown.begin(),r.shown.end());};
  collect(g.working);for(auto& preset:g.presets)collect(preset.rules);
 }
 for(auto& [target,view]:part.meshDisplay)referenced.insert(target);
 const auto height=GetEquipmentHeight(scope);
 const bool hasHeight=height!=EquipmentHeight{};
 const bool inactive=std::any_of(referenced.begin(),referenced.end(),[](auto& t){return InactiveModel(t.model);});
 const auto motionVersion=MotionProfileVersion(part);
 std::ostringstream text;text<<"WorldDiffProfile "<<(motionVersion?motionVersion:hasHeight?140:inactive?128:122)<<"\nSOURCE "<<std::quoted(scope)<<'\n';
 if(hasHeight)text<<"HEIGHT "<<height.enabled<<' '<<height.tenthsCm<<'\n';
 std::set<std::pair<std::string,uint32_t>> signatures;
 File metadata;if(!freshIdentity){
  const auto accepted=s.acceptedProfiles.find(scope);
  if(accepted!=s.acceptedProfiles.end()&&s.loadedFingerprints.contains(scope))ParseProfile(accepted->second,metadata,false);
  else if(s.migrating)ReadFile(Folder()/PathUtf8(scope+".wdp"),metadata);
 }
 if(metadata.source!=scope)metadata={};
 if(!freshIdentity&&s.migrating&&metadata.meshes.empty()){auto binding=s.data.bindings.find(scope);if(binding!=s.data.bindings.end())ReadFile(Folder()/PathUtf8(binding->second),metadata);if(metadata.source!=scope)metadata={};}
 // Flush against the last accepted outfit even when the actor is temporarily absent.
 // FollowPlayerOutfit replaces these paths/models only after pending edits are saved.
 auto savedModel=[&](const Model& m){return !s.trackingPlayer||std::find(s.outfit.paths.begin(),s.outfit.paths.end(),Normalize(m.relativePath))!=s.outfit.paths.end();};
 for(auto& m:s.models)if(m.equip==scope&&savedModel(m)){auto path=Normalize(m.relativePath);
  if(s.migrating&&!SameMaterialLayout(metadata,m)){metadata.stamps.erase(path);continue;}
  std::erase_if(metadata.meshes,[&](auto& mesh){return mesh.model==path;});AddModel(metadata,m);metadata.stamps[path]=ModelStamp(m);
 }
 for(auto& [path,stamp]:metadata.stamps)text<<"STAMP "<<std::quoted(path)<<' '<<stamp<<'\n';
 std::erase_if(metadata.meshes,[](auto& b){return InactiveModel(b.model);});
 for(auto& b:s.data.inactiveMeshes)if(referenced.count({b.model,b.index,true})||referenced.count({b.model,b.material,false}))metadata.meshes.push_back(b);
 for(auto& [key,name]:s.data.materialNames)if(key.first==scope)metadata.materialNames.emplace(key.second,name);
 for(auto& b:metadata.meshes)signatures.insert({ProfilePart(b.model),b.material});
 for(auto& t:referenced)if(!t.mesh)signatures.insert({ProfilePart(t.model),t.value});
 for(auto& [partName,hash]:signatures){
  auto name=metadata.materialNames.find(hash);
  if(name!=metadata.materialNames.end())text<<"MAT "<<std::quoted(partName)<<' '<<hash<<' '<<std::quoted(name->second)<<'\n';
 }
 for(auto& b:metadata.meshes)text<<"MESH "<<std::quoted(b.model)<<' '<<b.index<<' '<<b.material<<' '<<b.ordinal<<' '<<b.vertices<<' '<<b.indices<<' '<<b.lod<<'\n';text<<"DOCUMENT\n";
 // Old readers ignore the remainder of the equipment header. Count complete
 // records so even a cut exactly between two valid lines can be detected.
 std::ostringstream document;
 WriteDocument(document,part,true);
 const auto raw=document.str();
 const auto header=raw.find('\n');
 if(header==std::string::npos)return {};
 text<<raw.substr(0,header)<<" ROWS "<<(std::count(raw.begin(),raw.end(),'\n')-1)<<raw.substr(header);
 return text.str();
}
template<class Range,class Filter>
static bool SameEntries(const Range& current,const Range& saved,Filter belongs){
 auto it=saved.begin();
 for(const auto& entry:current)if(belongs(entry)){
  if(it==saved.end()||!(*it==entry))return false;
  ++it;
 }
 return it==saved.end();
}
static bool HasProfileEdits(const std::string& scope){
 const auto& s=Get();
 const auto found=s.profileSnapshots.find(scope);
 if(found==s.profileSnapshots.end())return HasConfiguration(scope);
 const auto& d=s.data;
 const auto& saved=*found->second;
 const auto belongs=[&](const auto& item){return item.scope==scope;};
 const auto key=[&](const auto& item){return item.first==scope;};
 return !SameEntries(d.shapeLibraries,saved.shapeLibraries,key)||
        !SameEntries(d.equipmentHeights,saved.equipmentHeights,key)||
        !SameEntries(d.transformModes,saved.transformModes,key)||
        !SameEntries(d.transforms,saved.transforms,belongs)||
        !SameEntries(d.hotkeys,saved.hotkeys,belongs)||
        !SameEntries(d.meshDisplay,saved.meshDisplay,[&](const auto& item){return Equip(item.first.model)==scope;})||
        !SameEntries(d.groups,saved.groups,belongs);
}
std::vector<std::string> ListExportTemplates(){
 std::vector<std::string> names;
 std::error_code ec;
 for(std::filesystem::directory_iterator it(Templates(),ec),end;!ec&&it!=end;it.increment(ec)){
  if(!it->is_regular_file(ec))continue;
  auto name=Utf8(it->path().filename().wstring());
  if(SafeFile(name))names.push_back(name);
 }
 std::sort(names.begin(),names.end());
 return names;
}
static bool DiskVersionMatches(const std::string& scope,bool exists,const std::string& bytes){
 auto& s=Get();
 auto previous=s.loadedFingerprints.find(scope);
 if(exists==(previous!=s.loadedFingerprints.end())&&(!exists||previous->second==Fingerprint(bytes)))return true;
 s.notice=std::string(exists?"装备预设已被外部修改：":"装备预设已被外部删除：")+scope+".wdp";
 s.conflict={scope,s.notice};
 return false;
}
// Supplying existingFile requests create-only export and returns the conflicting filename.
static bool WriteProfile(const std::string& scope,const std::string& requested,std::string* existingFile,bool freshIdentity,const char* requiredBackup=nullptr){
 if(existingFile){existingFile->clear();if(requested.empty())return false;}
 auto& s=Get();if(!s.storageReady||!EquipmentId(scope)||(!requested.empty()&&!s.migrating&&!CanEditScope(scope)))return false;std::string name=requested;if(name.empty())name=scope+".wdp";else if(PathUtf8(name).extension().empty())name+=".wdp";
 if(!SafeFile(name)){s.notice="预设文件名无效，请不要使用路径分隔符或 Windows 保留字符";return false;}
 if(requested.empty()&&!requiredBackup&&s.profileSnapshots.contains(scope)&&!HasProfileEdits(scope))return true;
 std::string content=ProfileText(scope,freshIdentity);if(content.empty())return false;
 File verified;
 if(!ParseProfile(content,verified,false)||verified.source!=scope){
  s.notice="预设超过容量限制或无法重新读取，原文件已保留："+name;
  if(requested.empty()&&!s.migrating&&s.outfitChanging)s.conflict={scope,s.notice};
  return false;
 }
 auto path=(requested.empty()?Folder():Templates())/PathUtf8(name);
 auto reportCollision=[&]{
  if(!existingFile)return false;
  WIN32_FIND_DATAW match{};
  HANDLE search=FindFirstFileW(path.c_str(),&match);
  if(search==INVALID_HANDLE_VALUE)return false;
  FindClose(search);
  *existingFile=Utf8(match.cFileName);
  return true;
 };
 if(reportCollision())return false;
 std::string before;if(!ReadText(path,before)){s.notice="预设文件读取失败，已停止保存："+name;return false;}
 std::error_code existsError;
 const bool exists=std::filesystem::exists(path,existsError);
 if(existsError)return false;
 if(requested.empty()&&!s.migrating&&!DiskVersionMatches(scope,exists,before))return false;
 auto key=requested.empty()?scope:"Template-"+Utf8(path.stem().wstring());bool backup=!existingFile&&!before.empty()&&content!=before&&(requiredBackup||!requested.empty()||!s.backedUpScopes.count(scope)||s.mismatchedScopes.count(scope));
 if(backup&&!Backup(key,before,requiredBackup?requiredBackup:requested.empty()?"edit":"export",!requiredBackup)){s.notice="备份失败，未替换预设文件";return false;}
 if((existingFile||content!=before)&&!AtomicText(path,content,exists&&!existingFile,&before)){
  if(reportCollision())return false;
  s.notice="预设文件保存失败："+name;return false;}
 if(backup){TrimBackups(key);if(requested.empty())s.backedUpScopes.insert(scope);}
 // Selecting the previously saved working preset after startup can yield
 // identical bytes. A successful logical save still ends startup mode.
 if(requested.empty()&&!s.migrating){
  s.initialPeerProfiles.erase(scope);
  s.sessionWorking[scope]=verified.fingerprint;
 }
 if(requested.empty()){s.data.bindings[scope]=name;s.loadedScopes.insert(scope);s.loadedFingerprints[scope]=verified.fingerprint;s.acceptedProfiles[scope]=content;
  s.profileWatches.erase(scope);if(s.conflict.scope==scope)s.conflict={};s.profileSnapshots[scope]=ProfileSnapshot(scope);s.mismatchedScopes.erase(scope);s.profileStatus[scope]="已载入装备预设："+name;}
 return true;
}
bool ExportProfile(const std::string& scope,const std::string& requested,std::string* existingFile){
 return WriteProfile(scope,requested,existingFile,false);
}
// Generated groups bind to exact model revisions. A material match alone
// cannot justify discarding the user's presets, rules or shortcut targets.
static bool MatchingMotionIds(const Group& group,const Model& model){
 if(group.motionKind!=MotionGroupKind::Advanced)return true;
 const auto& path=model.relativePath;
 auto first=group.members.lower_bound({path,0,true});
 if(first==group.members.end()||first->model!=path)return false;
 for(auto it=first;it!=group.members.end()&&it->model==path;++it){
  const auto index=it->value;
  if(index<model.meshes.size()&&model.meshes[index].index==index){
   if(model.meshes[index].groupId!=group.motionId)return false;
  }else{
   if(std::none_of(model.meshes.begin(),model.meshes.end(),[&](const auto& m){
    return m.index==index&&m.groupId==group.motionId;
   }))return false;
  }
 }
 return true;
}
static bool PrepareMotion(File& file,const std::string& scope,const std::vector<const Model*>& worn){
 for(const auto* model:worn){
  const auto key=Normalize(model->relativePath);
  std::optional<uint64_t> current,original;
  for(auto& group:file.document.groups)if(group.MeshScoped()){
   if(file.source!=scope)return false;
   auto saved=group.meshStamps.find(key);
   if(saved==group.meshStamps.end())continue;
   if(!MatchingMotionIds(group,*model))return false;
   if(!current)current=ModelStamp(*model);
   if(saved->second==*current)continue;
   if(!original){
    Model prior;
    if(!SameMaterialLayout(file,*model,&prior))return false;
    original=ModelStamp(prior);
   }
   if(saved->second!=*original)return false;
   saved->second=*current; // Runtime ownership still requires the exact live stamp.
  }
 }
 return true;
}
static std::vector<ProfileCandidate> ScanProfiles(const std::string& scope,const std::filesystem::path& folder,
                                                   const std::vector<const Model*>& worn){
 std::vector<ProfileCandidate> candidates;std::error_code ec;if(!EquipmentId(scope)||!std::filesystem::exists(folder,ec))return candidates;
 size_t count=0;for(std::filesystem::directory_iterator it(folder,ec),end;it!=end&&!ec;it.increment(ec)){if(++count>1024)break;if(!it->is_regular_file(ec))continue;auto name=Utf8(it->path().filename().wstring());if(!SafeFile(name))continue;File f;if(!ReadFile(it->path(),f,false))continue;
  if(f.meshes.empty()){f.catalogFallback=true;for(auto* model:worn)if(model->equip==f.source)AddModel(f,*model);}
  ProfileCandidate c;c.fingerprint=f.fingerprint;c.file=name;c.name=Utf8(it->path().stem().wstring());c.total=f.materials.size();auto lower=Lower(c.name);c.filenameMatch=lower==Lower(scope)||lower=="f_body"+Lower(scope.substr(2));
  VariantMapping plan(f,worn);
  c.hits=plan.sharedNames;c.total=plan.oldNames;
  c.currentMaterials=plan.newNames;c.missingMaterials=plan.missingNames.size();
  c.addedMaterials=plan.newNames-plan.sharedNames;c.unknownMaterials=plan.unknownNames;
  c.missingNames=plan.missingNames;c.addedNames=plan.addedNames;
  c.materialCoverage=plan.similarity();c.controlled=plan.controlled;c.resolved=plan.resolved;
  c.parts=plan.parts.size();c.coverage=c.controlled?double(c.resolved)/c.controlled:0;
  c.strong=plan.strong()&&PrepareMotion(f,scope,worn);candidates.push_back(std::move(c));
 }
 std::sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){if(a.strong!=b.strong)return a.strong;if(a.materialCoverage!=b.materialCoverage)return a.materialCoverage>b.materialCoverage;if(a.coverage!=b.coverage)return a.coverage>b.coverage;if(a.hits!=b.hits)return a.hits>b.hits;return a.file<b.file;});return candidates;
}
std::vector<ProfileCandidate> FindProfiles(const std::string& scope){
 return ScanProfiles(scope,Templates(),CurrentModels(scope,true));
}
std::future<std::vector<ProfileCandidate>> BeginProfileSearch(const std::string& scope){
 std::vector<Model> snapshot;
 for(auto* model:CurrentModels(scope,true))snapshot.push_back(*model);
 return std::async(std::launch::async,[scope,folder=Templates(),models=std::move(snapshot)]{
  std::vector<const Model*> worn;
  for(const auto& model:models)worn.push_back(&model);
  return ScanProfiles(scope,folder,worn);
 });
}
static bool ApplyFile(const std::string& scope,File& file,const std::string& name,bool fromRefresh=false){
 auto& s=Get();if(!s.storageReady||!EquipmentId(scope)||!SafeFile(name)||(s.trackingPlayer&&(!s.outfit.ready||s.outfitChanging||!std::any_of(s.outfit.paths.begin(),s.outfit.paths.end(),[&](auto& p){return !p.empty()&&Equip(p)==scope;}))))return false;
 bool activeMatch=false;for(auto* model:CurrentModels(scope,true))for(auto& mesh:model->meshes)if(mesh.materialId<model->materials.size()&&file.materials.count(model->materials[mesh.materialId].hash))activeMatch=true;
 if(!activeMatch){s.notice="模板与当前实际穿着的部位没有匹配，未导入";return false;}
 if(!PrepareMotion(file,scope,CurrentModels(scope,true))){
  s.notice="收拔刀变身组与当前模型不匹配，已保留原文件和当前编辑";return false;
 }
 VariantMapping plan(file,CurrentModels(scope,true));
 PendingTargets pending(file,scope);
 const auto worn=CurrentModels(scope,true);
 // A template replaces one complete equipment document. Library IDs are local
 // to that document, so importing another outfit cannot rebind a choice.
 auto mapShape=[&](ShapeId key){
  if(file.source==scope)return key;
  auto samePart=[&](auto model){return model->part==ProfilePart(key.path);};
  if(std::count_if(worn.begin(),worn.end(),samePart)==1)
   key.path=Normalize((*std::find_if(worn.begin(),worn.end(),samePart))->relativePath);
  else key.path.replace(key.path.find("_equip\\")+7,file.source.size(),scope);
  return key;
 };
 auto libraries=file.document.shapeLibraries;
 auto library=libraries.extract(file.source);
 if(library){
  auto& lib=library.mapped();
  for(auto& [id,set]:lib.sets)for(auto& [mid,m]:set.members)if(!m.Linked())m.key=mapShape(m.key);
  if(!ValidShapeLibrary(scope,lib)){s.notice="键组绑定无法唯一匹配，已取消导入";return false;}
  library.key()=scope;
 }
 bool shapeCollision=false;
 size_t skipped=0,mapped=0;std::vector<Group> groups;uint64_t next=s.data.nextId;std::map<uint64_t,uint64_t> groupIds;std::map<std::pair<uint64_t,uint64_t>,uint64_t> allPresets;
 for(const auto& original:file.document.groups){Group g=original;g.id=next++;g.scope=scope;g.members.clear();g.presets.clear();std::map<uint64_t,uint64_t> presetIds;
  if(g.MeshScoped()){
   // Generated mesh groups use exact model identity, never a material-based guess.
   if(file.source!=scope){skipped++;continue;}
   std::erase_if(g.meshStamps,[&](const auto& entry){
    auto model=std::find_if(worn.begin(),worn.end(),[&](const auto* item){return item->relativePath==entry.first;});
    return model!=worn.end()&&(ModelStamp(**model)!=entry.second||!MatchingMotionIds(original,**model));
   });
   if(g.meshStamps.empty()){skipped++;continue;}
  }
  auto mapSet=[&](const std::set<Target>& from){
   std::set<Target> to;
   for(auto& target:from){
    if(g.MeshScoped()){
     if(g.meshStamps.contains(target.model)){to.insert(target);mapped++;}
     else skipped++;
     continue;
    }
    if(auto dest=plan.resolve(target)){to.insert(*dest);mapped++;}
    else{to.insert(pending.park(target));skipped++;}
   }
   return to;
  };
  auto mapRules=[&](const Rules& from){
   Rules to;to.hidden=mapSet(from.hidden);to.shown=mapSet(from.shown);
   to.shapes=from.shapes;
   if(file.source!=scope){
    // Runtime still requires the exact mesh signature and original key.
    to.shapes.values.clear();
    for(auto& [id,value]:from.shapes.values){
     auto key=mapShape(id);
     if(!to.shapes.values.emplace(std::move(key),value).second)shapeCollision=true;
    }
   }
   return to;
  };
  g.shapeMembers.clear();
  for(auto& key:original.shapeMembers)
   if(!g.shapeMembers.insert(key.absolute?mapShape(key):key).second)shapeCollision=true;
  g.members=mapSet(original.members);g.working=mapRules(original.working);for(const auto& old:original.presets){Preset p=old;p.id=next++;p.rules=mapRules(old.rules);presetIds[old.id]=p.id;allPresets[{original.id,old.id}]=p.id;g.presets.push_back(std::move(p));}g.selected=presetIds.count(original.selected)?presetIds[original.selected]:0;g.defaultPreset=presetIds.count(original.defaultPreset)?presetIds[original.defaultPreset]:0;
  if(shapeCollision){s.notice="同一部位存在重复形态键绑定，已取消导入";return false;}
  if(g.main||!g.members.empty()||!g.shapeMembers.empty()||(!g.MeshScoped()&&original.members.empty())){groupIds[original.id]=g.id;groups.push_back(std::move(g));}
 }
 std::map<Target,MeshDisplay> meshDisplay;
 for(auto& [old,view]:file.document.meshDisplay){
  auto dest=plan.resolve(old);
  if(!dest){meshDisplay[pending.park(old)]=view;skipped++;continue;}
  const auto& target=*dest;
  auto model=std::find_if(s.models.begin(),s.models.end(),[&](auto& m){return Normalize(m.relativePath)==target.model;});if(model==s.models.end())continue;
  auto mesh=std::find_if(model->meshes.begin(),model->meshes.end(),[&](auto& m){return m.index==target.value;});if(mesh==model->meshes.end()||mesh->materialId>=model->materials.size())continue;
  MeshDisplay value=view;value.signature=model->signature;value.material=model->materials[mesh->materialId].hash;meshDisplay[target]=std::move(value);mapped++;
 }
 bool needsMapping=!file.document.meshDisplay.empty();for(auto& g:file.document.groups){if(!g.members.empty()||!g.working.hidden.empty()||!g.working.shown.empty())needsMapping=true;for(auto& p:g.presets)if(!p.rules.hidden.empty()||!p.rules.shown.empty())needsMapping=true;}
 if(groups.empty()||(needsMapping&&!mapped&&!plan.sameFamily())){s.notice="未能将预设绑定到当前装备，当前设置保持不变";return false;}
 std::set<Target> owners;for(auto& g:groups)if(!g.main&&!g.global&&!g.MeshScoped())for(auto& t:g.members)if(!owners.insert(t).second){s.notice="预设含有重复的普通分组归属，已取消载入";return false;}
 std::vector<TransformRule> transforms;
 for(auto& original:file.document.transforms){TransformRule r=original;r.id=next++;r.scope=scope;r.targets.clear();for(auto& t:original.targets){auto g=groupIds.find(t.group);auto p=allPresets.find({t.group,t.preset});if(g!=groupIds.end()&&(!t.preset||p!=allPresets.end()))r.targets.push_back({g->second,t.preset?p->second:0,t.stockBase});else skipped++;}if(original.targets.empty()||!r.targets.empty())transforms.push_back(std::move(r));}
 std::vector<PresetHotkey> hotkeys;
 for(auto& old:file.document.hotkeys){auto h=old;h.id=next++;h.scope=scope;h.targets.clear();for(auto& target:old.targets){auto g=groupIds.find(target.group);auto p=allPresets.find({target.group,target.preset});if(g!=groupIds.end()&&(!target.preset||p!=allPresets.end()))h.targets.push_back({g->second,target.preset?p->second:0});else{h.enabled=false;skipped++;}}hotkeys.push_back(std::move(h));}
 if(fromRefresh&&(groups.size()!=file.document.groups.size()||transforms.size()!=file.document.transforms.size()||
    hotkeys.size()!=file.document.hotkeys.size()||meshDisplay.size()!=file.document.meshDisplay.size()))return false;
 if(fromRefresh){
  for(size_t i=0;i<groups.size();++i)if(groups[i].presets.size()!=file.document.groups[i].presets.size())return false;
  for(size_t i=0;i<transforms.size();++i)if(transforms[i].targets.size()!=file.document.transforms[i].targets.size())return false;
  for(size_t i=0;i<hotkeys.size();++i)if(hotkeys[i].targets.size()!=file.document.hotkeys[i].targets.size())return false;
 }
 if(!fromRefresh&&!s.blockedScopes.count(scope)&&HasProfileEdits(scope)&&!Backup(scope,ProfileText(scope),"draft")){s.notice="当前编辑备份失败，已取消导入";return false;}
 auto original=s.data;auto snapshots=s.profileSnapshots;auto loaded=s.loadedFingerprints;auto blocked=s.blockedScopes;auto oldStatus=s.profileStatus;
 const auto targetFile=Folder()/PathUtf8(scope+".wdp");
 std::string before;std::error_code ec;
 if(!ReadText(targetFile,before)){s.notice="读取装备预设失败，已取消导入模板";return false;}
 const auto exists=std::filesystem::exists(targetFile,ec);
 if(ec||(fromRefresh&&Fingerprint(before)!=file.fingerprint))return false;
 if(!fromRefresh&&!s.blockedScopes.contains(scope)&&!DiskVersionMatches(scope,exists,before))return false;
 if(!before.empty()&&!Backup(scope,before,"import")){s.notice="备份失败，已取消导入模板";return false;}
 std::erase_if(s.data.inactiveMeshes,[&](auto& m){return Equip(m.model)==scope;});
 std::erase_if(s.data.materialNames,[&](auto& entry){return entry.first.first==scope;});
 s.data.equipmentHeights.erase(scope);
 if(auto height=file.document.equipmentHeights.find(file.source);height!=file.document.equipmentHeights.end())s.data.equipmentHeights[scope]=height->second;
 for(auto& [hash,materialName]:file.materialNames)s.data.materialNames[{scope,hash}]=materialName;
 s.data.inactiveMeshes.insert(s.data.inactiveMeshes.end(),pending.bindings.begin(),pending.bindings.end());
 s.data.shapeLibraries.erase(scope);
 if(library)s.data.shapeLibraries.insert(std::move(library));
 std::erase_if(s.data.hotkeys,[&](auto& h){return h.scope==scope;});s.data.hotkeys.insert(s.data.hotkeys.end(),hotkeys.begin(),hotkeys.end());if(s.hotkeyDraft.scope==scope)s.hotkeyDraft={};s.captureHotkey=false;s.keysAllowed=false;
 s.data.transformModes.erase(scope);if(auto mode=file.document.transformModes.find(file.source);mode!=file.document.transformModes.end())s.data.transformModes[scope]=mode->second;std::erase_if(s.data.transforms,[&](auto& r){return r.scope==scope;});s.data.transforms.insert(s.data.transforms.end(),transforms.begin(),transforms.end());ResetTransforms();
 std::erase_if(s.data.meshDisplay,[&](auto& entry){return Equip(entry.first.model)==scope;});s.data.meshDisplay.insert(meshDisplay.begin(),meshDisplay.end());
 auto& all=s.data.groups;all.erase(std::remove_if(all.begin(),all.end(),[&](auto& g){return g.scope==scope;}),all.end());all.insert(all.end(),groups.begin(),groups.end());s.data.nextId=next;s.data.bindings[scope]=scope+".wdp";Main(scope);EnsureTransformMode(s.data,scope);s.blockedScopes.erase(scope);s.profileSnapshots.erase(scope);if(before.empty())s.loadedFingerprints.erase(scope);else s.loadedFingerprints[scope]=Fingerprint(before);
 if(!WriteProfile(scope,{},nullptr,true)){s.data=std::move(original);s.profileSnapshots=std::move(snapshots);s.loadedFingerprints=std::move(loaded);s.blockedScopes=std::move(blocked);s.profileStatus=std::move(oldStatus);ResetTransforms();return false;}
 TrimBackups(scope);s.backedUpScopes.insert(scope);
 Changed("已从模板 "+name+" 导入 → "+EquipmentLabel(scope)+"，保存为 "+scope+".wdp"+(skipped?"；有 "+std::to_string(skipped)+" 条记录已保留，当前未应用":""));return true;
}
bool ApplyProfile(const std::string& scope,const std::string& name,const std::string& expected){File file;if(!SafeFile(name)||!ReadFile(Templates()/PathUtf8(name),file)){Get().notice="无法读取模板文件："+name;return false;}if(Get().conflict||(!expected.empty()&&expected!=file.fingerprint)){Get().notice="存在保存冲突或模板已变化，请处理后刷新列表";return false;}
 return ApplyFile(scope,file,name);
}
bool RebindEquipmentProfile(const std::string& scope){File file;if(!EquipmentId(scope)||!ReadFile(Folder()/PathUtf8(scope+".wdp"),file))return false;return ApplyFile(scope,file,scope+".wdp");}
bool AutoFindProfile(const std::string& scope,bool automatic){
 return ApplyUniqueProfile(scope,FindProfiles(scope),automatic);
}
bool ApplyUniqueProfile(const std::string& scope,const std::vector<ProfileCandidate>& candidates,bool automatic){
 auto& s=Get();std::vector<const ProfileCandidate*> strong;for(auto& c:candidates)if(c.strong)strong.push_back(&c);
 if(strong.size()==1)return ApplyProfile(scope,strong[0]->file,strong[0]->fingerprint);
 if(!automatic)s.notice=strong.size()>1?"多个模板都匹配当前模型，请使用手动查找选择":"没有可自动应用的模板，请使用手动查找";return false;
}
void InitializeProfiles(){std::error_code ec;std::filesystem::create_directories(Folder(),ec);std::filesystem::create_directories(Templates(),ec);}
bool SaveEquipmentProfiles(){auto& s=Get();if(!s.storageReady)return false;std::set<std::string> scopes;for(auto& g:s.data.groups)scopes.insert(g.scope);for(auto& scope:scopes)if(!s.blockedScopes.count(scope)&&(HasConfiguration(scope)||s.profileSnapshots.count(scope)))if(!ExportProfile(scope))return false;return true;}
void SaveProfiles(){SaveEquipmentProfiles();}
bool ArchiveConflictDraft(){
 auto& s=Get();
 if(!s.conflict)return false;
 const auto scope=s.conflict.scope;
 const auto draft=ProfileText(scope);
 File verified;
 if(!draft.empty()&&!ParseProfile(draft,verified,false)){
  // Do not present an over-limit draft as an importable WDP.
  const auto recovery=BackupFolder(scope)/PathUtf8("recovery-"+Fingerprint(draft)+".txt");
  if(AtomicText(recovery,draft)){
   s.notice="超限草稿已另存为恢复文本，请勿将其直接当作预设导入。";return true;
  }
  s.notice="无法另存恢复文本，编辑仍在内存中。";return false;
 }
 if(draft.empty()||!Backup(scope,draft,"conflict")){
  s.notice="草稿备份失败，编辑仍在内存中。请检查备份目录。";return false;
 }
 s.notice="已保留旧外观草稿，位置为 Backups/"+scope;return true;
}
bool ResolveProfileConflict(bool acceptDisk){
 auto& s=Get();
 if(!s.conflict)return false;
 const auto scope=s.conflict.scope;
 if(!acceptDisk){
  if(!ExportProfile(scope))return false;
  s.conflict={};s.notice="保存检查通过，正在重新识别。";return true;
 }
 if(!ArchiveConflictDraft())return false;
 const auto backupNotice=s.notice;
 // Never replace the draft with an unfinished or unreadable external file.
 auto path=Folder()/PathUtf8(scope+".wdp");
 std::error_code ec;
 File candidate;
 if((std::filesystem::exists(path,ec)&&(!ReadFile(path,candidate,false)||candidate.source!=scope))||ec){
  s.notice="外部预设尚未写完或无法读取，仍保留当前草稿。";return false;
 }
 s.conflict={};s.profileWatches.erase(scope);
 if(s.outfitChanging||!s.outfit.ready){
  EraseScope(scope);
  s.loadedScopes.erase(scope);s.profileSnapshots.erase(scope);s.loadedFingerprints.erase(scope);
  s.acceptedProfiles.erase(scope);s.blockedScopes.erase(scope);s.profileStatus.erase(scope);
  ResetTransforms();
 }else LoadEquipmentProfile(scope);
 s.notice=backupNotice+"。已按磁盘文件重新识别。";return true;
}
void TickProfiles(){
 auto& s=Get();
 if(!s.data.autoFind||!s.storageReady||s.outfitChanging||s.conflict)return;
 const DWORD now=GetTickCount();
 std::set<std::string> active;
 for(auto& p:s.outfit.paths)if(!p.empty())active.insert(Equip(p));
 for(const auto& scope:active){
  auto& last=s.profileAttempts[scope];
  if(last&&now-last<1500)continue;
  last=now;
  auto& watch=s.profileWatches[scope];
  auto path=Folder()/PathUtf8(scope+".wdp");
  std::error_code ec;
  const bool exists=std::filesystem::exists(path,ec);
  if(ec)continue;
  std::string fingerprint;
  if(exists){
   const auto size=std::filesystem::file_size(path,ec);
   if(ec||!size||size>MaxProfileBytes){watch={};continue;}
   const auto modified=std::filesystem::last_write_time(path,ec);
   if(ec)continue;
   // Metadata filters most polls. A periodic content check also catches
   // same-size replacements that retained the original timestamp.
   if(watch.pending.empty()&&watch.size==size&&watch.modified==modified&&watch.verified&&now-watch.verified<15000)continue;
   std::string raw;
   if(!ReadProfileBytes(path,raw))continue;
   fingerprint=Fingerprint(raw);
   watch.size=size;watch.modified=modified;watch.verified=now;
   auto saved=s.loadedFingerprints.find(scope);
   if(saved!=s.loadedFingerprints.end()&&saved->second==fingerprint){watch.pending.clear();continue;}
  }else{
   watch.verified=0;watch.size=0;
   if(!s.loadedFingerprints.contains(scope)&&!s.blockedScopes.contains(scope)){watch.pending.clear();continue;}
   fingerprint="missing";
  }
  if(!s.blockedScopes.contains(scope)&&HasProfileEdits(scope)){
   watch.pending=fingerprint;continue;
  }
  // Observe an external replacement twice before installing it, including deletion.
  if(watch.pending!=fingerprint){watch.pending=fingerprint;continue;}
  if(exists){
   File parsed;
   if(!ReadFile(path,parsed,false)||parsed.fingerprint!=fingerprint)continue;
  }
  watch.pending.clear();
  LoadEquipmentProfile(scope);
 }
}
#include "Storage.inl"
#include "AdvancedMotion.inl"
#include "StockMotion.inl"
uint64_t StableModelStamp(const Model& model){return ModelStamp(model);}
void BeginPeerSession(){
 // A peer may first enter hours after a working preset was saved. Do not
 // mistake "first seen by this character" for "present at game startup".
 Get().sessionWorking.clear();
 auto& initial=Get().initialPeerProfiles;initial.clear();
 std::error_code ec;
 for(std::filesystem::directory_iterator it(Folder(),ec),end;!ec&&it!=end;it.increment(ec)){
  const auto& path=it->path();
  auto name=Lower(Utf8(path.filename().wstring()));
  if(name.size()!=14||!name.ends_with(".wdp")||!EquipmentId(name.substr(0,10)))continue;
  std::error_code error;
  ProfileWatch info;info.modified=it->last_write_time(error);if(error)continue;
  info.size=it->file_size(error);
  if(!error&&info.size&&info.size<=MaxProfileBytes)initial.emplace(name.substr(0,10),info);
 }
}
static bool PeerMatches(File& file,const Model& model){
 return model.equip==file.source&&!model.meshes.empty()&&MatchesModel(file,model)&&PrepareMotion(file,model.equip,{&model});
}
bool AcceptedPeerModel(const std::string& scope,const Model& model){
 const auto& accepted=Get().acceptedProfiles;
 auto it=accepted.find(scope);File file;
 return it!=accepted.end()&&ParseProfile(it->second,file,false,false)&&file.source==scope&&PeerMatches(file,model);
}
bool ReadPeerProfile(const std::string& scope,const std::vector<const Model*>& models,Document& document,std::string& revision){
 // Canonical files only: no template search, import, backup, migration or save.
 if(!EquipmentId(scope)||models.empty())return false;
 auto path=Folder()/PathUtf8(scope+".wdp");
 std::error_code ec;auto modified=std::filesystem::last_write_time(path,ec);
 std::string raw;
 if(ec||!ReadProfileBytes(path,raw)||modified!=std::filesystem::last_write_time(path,ec)||ec)return false;
 auto& initial=Get().initialPeerProfiles;bool startup=false;
 if(auto it=initial.find(scope);it!=initial.end()){
  auto& info=it->second;
  if(info.modified==modified&&info.size==raw.size()){
   const auto hash=Fingerprint(raw);
   if(info.pending.empty())info.pending=hash;
   startup=info.pending==hash;
  }
  if(!startup)initial.erase(it);
 }
 File file;
 if(!ParseProfile(raw,file,false,startup)||file.source!=scope)return false;
 for(auto* model:models)if(!model||model->equip!=scope||model->meshes.empty())return false;
 if(!BindEquipment(file,scope,models))return false;
 document=std::move(file.document);revision=file.fingerprint;return true;
}
}
