#include "../src/State.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace worlddiff;
using namespace worlddiff::app;
namespace fs=std::filesystem;

static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static Model Part(const std::string& part,const std::vector<std::string>& materials){
 Model m;m.equip="pl105_0000";m.part=part;m.relativePath="pl\\f_equip\\pl105_0000\\"+part+"\\mod\\asset";
 for(auto& name:materials){
  auto hash=MaterialNameHash(name);Mesh mesh;mesh.index=(uint32_t)m.meshes.size();mesh.materialId=(uint16_t)mesh.index;
  mesh.vertexCount=uint16_t(10+hash%5000);mesh.indexCount=mesh.vertexCount*3;mesh.lod=65535;
  m.materials.push_back({name,hash});m.meshes.push_back(mesh);
 }
 m.signature=MeshOrderSignature(m);return m;
}
int main(int argc,char** argv){try{
 auto& s=Get();auto root=fs::temp_directory_path()/("WorldDiffVariant_"+std::to_string(GetTickCount64()));
 auto reset=[&](const fs::path& directory){
  std::destroy_at(&s);std::construct_at(&s);
  s.directory=directory;s.configPath=directory/L"Settings.cfg";InitializeProfiles();
 };
 reset(root);
 auto body=Part("body",{"shared","moved","exclusive","a","b","c","d","e"}),legs=Part("leg",{"boots"});
 auto alternateBody=Part("body",{"shared","a","b","c","d","e"}),alternateLegs=Part("leg",{"moved","boots"});
 // Keep the template family overlap above the automatic-selection reference.
 for(int i=0;i<20;i++){
  auto extra=Part("body",{"anchor"+std::to_string(i)});
  for(auto* m:{&body,&alternateBody}){
   auto mesh=extra.meshes.front();mesh.index=(uint32_t)m->meshes.size();mesh.materialId=(uint16_t)m->materials.size();
   m->materials.push_back(extra.materials.front());m->meshes.push_back(mesh);
  }
 }
 alternateLegs.meshes[0].vertexCount+=7;alternateLegs.meshes[0].indexCount+=21;
 const auto scope=body.equip;s.models={body,legs};
 auto& main=Main(scope);SetVisible(main,{body.relativePath,0,true},true);SetVisible(main,{body.relativePath,1,true},false);SavePreset(main,"default");
 uint64_t id=0;Check(CreateGroup("optional",scope,false,{{body.relativePath,body.materials[2].hash,false}},id),"create optional group");
 auto* group=Find(id);SetVisible(*group,{body.relativePath,2,true},false);SavePreset(*group,"hide");
 auto hotkey=CreateHotkey(scope,"combo");SetHotkeyTarget(hotkey,0,{id,group->presets[0].id});SetMeshNote(body,2,"optional note");
 Check(Save()&&ExportProfile(scope,"shared"),"initial save");
 s.models={alternateBody,alternateLegs};Check(AutoFindProfile(scope),"recognize moved mesh with other source mesh absent");
 Check(Main(scope).presets.front().rules.hidden.count({legs.relativePath,0,true}),"moved rule follows body to leg");
 Check(!s.data.inactiveMeshes.empty(),"missing rules parked");
 Check(!Hidden(body.relativePath,2,alternateBody.materials[2].hash),"old index cannot hide its replacement");
 Main(scope).presets.front().name="edited";Check(Save()&&ExportProfile(scope,"both"),"save and export alternate");
 Check(LoadEquipmentProfile(scope)&&!s.data.inactiveMeshes.empty(),"inactive bindings reload from disk");
 body.meshes[2].vertexCount+=3;body.meshes[2].indexCount+=9;
 s.models={body,legs};Check(LoadEquipmentProfile(scope),"automatic reverse load after absent mesh geometry edit");
 Check(s.data.inactiveMeshes.empty()&&Main(scope).presets.front().name=="edited","reverse load recovers bindings and keeps edits");
 Check(Hidden(body.relativePath,2,body.materials[2].hash)&&MeshView(s.models[0],2)&&MeshView(s.models[0],2)->note=="optional note","optional visibility and note restored");
 Check(s.data.hotkeys.size()==1&&ValidateHotkey(s.data.hotkeys.front(),s.data,true),"scheme retained");
 Check(s.data.hotkeys.front().targets.size()==1&&Find(s.data.hotkeys.front().targets[0].group)->name=="optional","scheme still targets restored group");
 Check(ApplyProfile(scope,"both.wdp")&&s.data.inactiveMeshes.empty()&&Hidden(body.relativePath,2,body.materials[2].hash),"exported alternate template keeps inactive bindings");
 fs::remove(s.directory/L"Templates/both.wdp");
 s.models={alternateBody,alternateLegs,Part("wst",{"moved"})};
 Check(AutoFindProfile(scope)&&!s.data.inactiveMeshes.empty(),"family recognition can retain unresolved mesh rules");
 Check(ApplyProfile(scope,"shared.wdp")&&!s.data.inactiveMeshes.empty(),"manual partial import parks ambiguous targets");
 Check(!Main(scope).presets.front().rules.hidden.count({legs.relativePath,0,true}),"no arbitrary cross-part target chosen");

 {
  reset(root/L"duplicates");
  auto source=Part("body",{"fabric","fabric","anchor"});
  source.meshes[1].materialId=0;
  source.meshes[1].vertexCount+=5;source.meshes[1].indexCount+=15;
  s.models={source};auto& g=Main(scope);
  SetVisible(g,{source.relativePath,0,true},false);SavePreset(g,"one mesh");
  Check(ExportProfile(scope,"mesh-only"),"single-mesh rule template");
  Check(SetMeshNote(source,1,"second")&&Save(),"save sibling note and visibility");
  auto canonical=s.directory/L"Presets/pl105_0000.wdp";
  auto bytes=[&]{std::ifstream in(canonical,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
  const auto before=bytes();
  auto edited=source;
  for(auto& mesh:edited.meshes){
   mesh.vertexCount=300;mesh.indexCount=900;mesh.lod=1;mesh.raw[2]=44;
  }
  edited.signature=MeshOrderSignature(edited);
  s.models={edited};
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.empty()&&!s.mismatchedScopes.contains(scope),
        "changing vertex/index counts and LOD should never park same-material meshes");
  Check(Main(scope).presets[0].rules.hidden==std::set{Target{source.relativePath,0,true}}&&
        MeshView(edited,1)&&MeshView(edited,1)->note=="second","preserve individual sibling visibility and note");
  Check(Save()&&bytes()==before&&ProfileBackups(scope).empty(),"geometry-only reload does not rewrite or back up WDP");
  s.models={source};
  uint64_t materialGroup=0;Check(CreateGroup("whole material",scope,true,{{source.relativePath,source.materials[0].hash,false}},materialGroup),"duplicate material group");
  SetVisible(*Find(materialGroup),{source.relativePath,source.materials[0].hash,false},false);SavePreset(*Find(materialGroup),"all fabric");
  Check(ExportProfile(scope,"duplicate"),"duplicate source export");
  auto reordered=source;std::swap(reordered.meshes[0].vertexCount,reordered.meshes[1].vertexCount);std::swap(reordered.meshes[0].indexCount,reordered.meshes[1].indexCount);
  s.models={reordered};Check(ApplyProfile(scope,"duplicate.wdp"),"duplicate import");
  Check(Main(scope).presets[0].rules.hidden==std::set{Target{source.relativePath,0,true}}&&
        MeshView(reordered,1)&&MeshView(reordered,1)->note=="second","swapped counts never swap sibling assignments");
  reordered.meshes[0].vertexCount=300;reordered.meshes[1].vertexCount=300;
  reordered.meshes[0].indexCount=900;reordered.meshes[1].indexCount=900;
  auto extra=reordered.meshes[0];extra.index=3;reordered.meshes.push_back(extra);
  s.models={reordered};Check(ApplyProfile(scope,"duplicate.wdp"),"new sibling plus whole-material import");
  Check(s.data.inactiveMeshes.empty()&&Main(scope).presets[0].rules.hidden==std::set{Target{source.relativePath,0,true}}&&
        MeshView(reordered,1)&&!MeshView(reordered,3),"new sibling leaves existing ordinal bindings intact");
  auto wholeGroup=std::find_if(s.data.groups.begin(),s.data.groups.end(),[](auto& x){return x.name=="whole material";});
  Check(wholeGroup!=s.data.groups.end()&&wholeGroup->presets[0].rules.hidden.count({source.relativePath,source.materials[0].hash,false}),"whole material includes new same-material meshes");
  // An unrelated mesh now occupies the old index of sibling 2.
  auto reduced=edited;reduced.meshes.erase(reduced.meshes.begin()+1);reduced.meshes.back().index=1;
  s.models={reduced};
  Check(ApplyProfile(scope,"duplicate.wdp")&&s.data.inactiveMeshes.size()==1&&
        s.data.inactiveMeshes.front().ordinal==1&&!MeshView(reduced,1),"only missing sibling stays pending");
  auto summaries=FindProfiles(scope);auto summary=std::find_if(summaries.begin(),summaries.end(),[](auto& f){return f.file=="duplicate.wdp";});Check(summary!=summaries.end()&&summary->materialCoverage==1&&summary->resolved<summary->controlled,"material similarity never implies every control resolved");
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.size()==1,"missing sibling stays parked across reload");
  auto shifted=Part("body",{"anchor","fabric","fabric"});
  s.models={shifted};
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.empty()&&MeshView(shifted,2)&&
        MeshView(shifted,2)->note=="second"&&Main(scope).presets[0].rules.hidden.count({source.relativePath,1,true}),
        "restored sibling follows material ordinal, not its old absolute slot");
  // Older WDPs can hold a parked note AND an unreferenced live catalog row at the same ordinal.
  Check(ApplyProfile(scope,"duplicate.wdp"),"new live catalog");
  auto legacy=bytes();
  std::ostringstream live,parked;
  live<<std::quoted(shifted.relativePath)<<" 2 ";
  const std::string alias="?variant\\1\\f_equip\\"+scope+"\\body\\pending";
  parked<<std::quoted(alias)<<" 2 ";
  auto at=legacy.find("MESHVIEW "+live.str());Check(at!=std::string::npos,"old note for legacy fixture");
  legacy.replace(at+9,live.str().size(),parked.str());
  auto end=legacy.find("DOCUMENT\n");
  legacy.insert(end,"MESH "+parked.str()+std::to_string(shifted.materials[1].hash)+" 1 40 120 1\n");
  {std::ofstream out(canonical,std::ios::binary);out<<legacy;}
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.empty()&&MeshView(shifted,2)&&
        MeshView(shifted,2)->note=="second","a previously parked note can reclaim an unreferenced catalog slot");
  auto conflict=legacy;
  auto rows=conflict.find(" ROWS ");Check(rows!=std::string::npos,"fixture document has a row count");
  auto n=std::stoul(conflict.substr(rows+6));conflict.replace(rows+6,std::to_string(n).size(),std::to_string(n+1));
  conflict+="MESHVIEW "+live.str()+"0 "+std::to_string(shifted.materials[1].hash)+" -1 \"newer\"\n";
  {std::ofstream out(canonical,std::ios::binary);out<<conflict;}
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.size()==1&&MeshView(shifted,2)&&
        MeshView(shifted,2)->note=="newer"&&s.data.meshDisplay.size()==2,
        "a parked note cannot overwrite a current note on the same sibling");
  s.models={Part("leg",{"fabric","anchor"}),Part("wst",{"fabric"})};
  Check(ApplyProfile(scope,"mesh-only.wdp")&&!s.data.inactiveMeshes.empty(),"unresolved cross-part rule stays pending");
  Check(Main(scope).presets[0].rules.hidden.size()==1,"all-pending preset retains its rule");
 }
 {
  // A small armor set can lose several optional pieces while every remaining
  // material still has an exact counterpart. Mixed outfits must round trip too.
  reset(root/L"subset");
  auto full=Part("body",{"toggle","fixed","detail","extra"}),partial=Part("body",{"detail","fixed"});
  s.models={full,legs};
  auto& g=Main(scope);
  SetVisible(g,{full.relativePath,0,true},false);SetVisible(g,{full.relativePath,2,true},false);
  SetVisible(g,{legs.relativePath,0,true},false);
  Check(SavePreset(g,"with optional pieces")&&SetMeshNote(full,0,"toggle")&&Save(),"save full armor");
  const auto groupId=g.id;
  const auto key=Target{legs.relativePath,0,true};
  const auto current=Target{partial.relativePath,0,true};
  s.models={partial};
  Check(LoadEquipmentProfile(scope)&&Find(groupId)&&s.data.inactiveMeshes.size()==1&&
        Main(scope).presets[0].rules.hidden.contains(key)&&Main(scope).presets[0].rules.hidden.contains(current)&&
        !MeshView(partial,0)&&Save()&&ProfileBackups(scope).empty(),"remap only worn part without rewriting original");
  Document peer;std::string revision;
  Check(ReadPeerProfile(scope,{&partial},peer,revision)&&peer.groups.front().presets[0].rules.hidden.contains(current)&&
        peer.inactiveMeshes.size()==1,"partial peer also uses material order");
  Main(scope).presets[0].name="kept";
  Check(Save()&&ProfileBackups(scope).size()==1,"editing the subset backs up the original once");
  s.models={full,legs};
  Check(LoadEquipmentProfile(scope)&&s.data.inactiveMeshes.empty()&&Find(groupId)&&
        Main(scope).presets[0].name=="kept"&&Main(scope).presets[0].rules.hidden==std::set<Target>{
          {full.relativePath,0,true},{full.relativePath,2,true},key}&&MeshView(full,0)&&
        MeshView(full,0)->note=="toggle","missing targets return without losing edits or unworn parts");
  auto unrelated=Part("body",{"new","fixed"});
  s.models={unrelated};
  Check(!LoadEquipmentProfile(scope)&&s.mismatchedScopes.contains(scope),"partial overlap alone cannot activate an unrelated mod");
 }
 if(argc==3){
  reset(root/L"Mei");
  s.models=LoadCatalog(PathUtf8(argv[1]));fs::copy_file(PathUtf8(argv[2]),s.directory/L"Templates/Mei_梅.wdp");
  auto files=FindProfiles(scope);Check(files.size()==1&&files[0].strong&&files[0].coverage==1,"Mei live-model fixture fully matched");
  Check(files[0].hits==58&&files[0].total==59&&files[0].currentMaterials==58&&files[0].controlled==93&&files[0].resolved==93&&files[0].missingMaterials==1&&files[0].addedMaterials==0,"Mei name and control metrics include unused missing iris correctly");
  std::cout<<"Mei materials "<<files[0].materialCoverage*100<<"%, controls "<<files[0].resolved<<"/"<<files[0].controlled<<"\n";
  Check(AutoFindProfile(scope)&&s.data.groups.size()==8&&s.data.inactiveMeshes.empty(),"Mei version 115 imports all eight groups");
  size_t presets=0;for(auto& g:s.data.groups)presets+=g.presets.size();Check(presets==18,"all 18 Mei presets");
  auto head=std::find_if(s.models.begin(),s.models.end(),[](auto& m){return m.part=="helm";});
  Check(head!=s.models.end()&&Main(scope).presets.front().rules.shown.count({Normalize(head->relativePath),0,true}),"Mei facial rule reached current head mesh");
  // Reconstruct the no-expression mesh tables from the original 115 template
  // to exercise a return to the old indices without replacing any game asset.
  std::ifstream input(PathUtf8(argv[2]));std::string line;
  std::map<uint32_t,std::string> names;std::map<std::string,Model> oldParts;
  while(std::getline(input,line)&&line!="DOCUMENT"){
   std::istringstream row(line);std::string tag,path,name;row>>tag;
   if(tag=="MAT"){uint32_t hash;row>>std::quoted(path)>>hash>>std::quoted(name);names[hash]=name;}
   if(tag=="MESH"){
    uint32_t hash,ordinal;Mesh mesh;row>>std::quoted(path)>>mesh.index>>hash>>ordinal>>mesh.vertexCount>>mesh.indexCount>>mesh.lod;
    Model& m=oldParts[path];m.equip=scope;m.relativePath=path;m.part=ProfilePart(path);mesh.materialId=(uint16_t)m.materials.size();
    m.materials.push_back({names.at(hash),hash});m.meshes.push_back(mesh);
   }
  }
  Document original;Check(ReadDocument(input,original),"read unmodified Mei source document");
  auto expression=s.models;s.models.clear();for(auto& [path,m]:oldParts){m.signature=MeshOrderSignature(m);s.models.push_back(m);}
  Check(LoadEquipmentProfile(scope),"automatic reverse to reconstructed no-expression model tables");
  for(auto& old:original.groups){
   auto g=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](auto& group){return group.name==old.name;});
   Check(g!=s.data.groups.end()&&g->members==old.members&&g->presets.size()==old.presets.size(),"Mei group membership round trip");
   for(size_t i=0;i<old.presets.size();i++)Check(g->presets[i].rules.hidden==old.presets[i].rules.hidden&&g->presets[i].rules.shown==old.presets[i].rules.shown,"every stored Mei preset rule round trips to original mesh");
  }
  s.models=expression;Check(LoadEquipmentProfile(scope),"Mei switches forward again from canonical file");
 }
 std::cout<<"PASS variant forward/reverse, shared materials, subset changes, mixed armor and parked rules\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
