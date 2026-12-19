Document LibraryDocument(){
 Document doc;auto& lib=doc.shapeLibraries[scope];lib.nextId=7;
 auto& set=lib.sets[1];set.name="胸型";
 set.members[2]={ShapeMember::Link("Size"),.25f};
 set.members[3]={key,.1f};
 auto& a=set.options[4];a.name="大";a.weights[2]=.75f;a.weights[3]=0.f;
 auto& b=set.options[6];b.name="小";b.weights[3]=std::nullopt;
 Group g;g.main=true;g.id=1;g.scope=scope;g.name="主列表";g.working.shapes.choices[1]={4,1};
 g.presets={{2,"日常",g.working},{3,"战斗",g.working}};
 g.presets[1].rules.shapes.choices[1]={6,1};
 g.defaultPreset=g.selected=2;doc.groups.push_back(g);doc.nextId=4;
 return doc;
}
void EquipmentSets(){
 const shape::Intent::Link link{1,file,"Size"};
 auto d=LibraryDocument();
 auto piece=shape::Piece{1,101,102,file};
 auto resolve=[&](){shape::Intent i;i.Add(piece,d,{},d);return i;};
 auto& lib=d.shapeLibraries.at(scope);
 auto& r=d.groups.front().working.shapes;
 r.choices[1].strength=.5f;
 auto i=resolve();check(i.linked.at(link).value==.5f&&i.values.at(key).value==.05f,"strength interpolates from per-member base");
 r.choices[1].strength=0;check(resolve().linked.at(link).value==.25f,"zero strength returns to base");
 r.choices[1]={4,1};
 lib.sets[1].name="胸型改名";lib.sets[1].options[4].name="大改名";
 check(resolve().linked.at(link).value==.75f,"stable IDs survive rename");
 auto& waist=lib.sets[7];waist.name="腰型";waist.members[8]={ShapeMember::Link("Size"),0};
 waist.members[9]={ShapeMember::Link("Waist"),0};waist.options[10].name="纤细";
 waist.options[10].weights={{8,.9f},{9,.4f}};lib.nextId=11;
 r.choices[7]={10,1};
 check(resolve().linked.at(link).value==.75f&&resolve().linked.size()==2,"oldest set wins a duplicate, independent keys stack");
 r.linked["Size"]=.31f;
 check(resolve().linked.at(link).Priority()<resolve().values.at(key).Priority(),"free master overrides a grouped mesh");
 r.linked.clear();r.values[key]=.84f;
 check(resolve().values.at(key).value==.84f,"free mesh wins over option");
 r.values.clear();check(resolve().values.at(key).value==0,"returning a pin restores grouped zero");
 auto copy=d.groups.front();copy.id=11;copy.name="外套";copy.presets.clear();copy.selected=copy.defaultPreset=0;copy.main=false;
 copy.working.shapes.choices.clear();copy.working.shapes.choices[1]={6,1};d.groups.push_back(copy);
 check(resolve().values.at(key).release,"ordinary group overrides main");
 d.groups[1].working.shapes.choices[1]={0,1};
 check(resolve().values.empty()&&resolve().linked.at(link).value==.9f,"off masks same group but permits another set");
 d.groups[1].working.shapes.choices.clear();
 check(resolve().values.at(key).value==0,"unspecified falls through");
 {
  auto layered=d;
  auto global=copy;global.id=12;global.global=true;global.working.shapes.choices[1]={6,1};
  layered.groups.push_back(global);
  shape::Intent intent;intent.Add(piece,layered,{},layered);
  check(intent.values.at(key).release&&intent.linked.at(link).value==.25f,"global selection beats the main set and its competing master");
  layered.groups.front().working.shapes.values[key]=.38f;
  intent={};intent.Add(piece,layered,{},layered);
  check(intent.values.at(key).value==.38f&&!intent.values.at(key).release,"direct adjustment outranks even global composition");
 }
 auto serialize=[&](){std::ostringstream os;WriteDocument(os,d,true);return os.str();};
 auto text=serialize();
 check(text.starts_with("WorldDiffEquipment 150")&&text.find("KGDEF ")!=std::string::npos&&
       text.find("SHGROUP ")==std::string::npos,"new document uses no WSK author catalog");
 auto parse=[&](const std::string& raw){std::istringstream in(raw);Document read;return ReadDocument(in,read,false);};
 check(parse(text),"round trip valid references");
 for(auto malformed:{"SHCHOICE 1 0 1 4 1","KGSET \"pl105_0000\" 1 6 777 1 1","KGDEF \"pl105_0000\" 1 \"bad\"",
                     "KGKEY \"pl105_0000\" 1 5 5 \"\" \"\" \"Size\" 0 1","KGSET \"pl105_0000\" 1 4 2 1 nan"}){
  check(!parse(text+malformed+"\n"),"malformed or duplicate resources rejected");
 }
 d.groups[0].working.shapes.choices[1]={10,1};check(!parse(serialize()),"option from another set cannot bind");
 d.groups[0].working.shapes.choices[1]={4,1};
 d.groups[0].working.shapes.choices[99]={0,1};check(!parse(serialize()),"dangling set rejected even when off");
 d.groups[0].working.shapes.choices.erase(99);
 auto motion=LibraryDocument();TransformRule tr;tr.scope=scope;tr.id=4;tr.name="HP";tr.condition.kind=ConditionKind::Health;
 tr.condition.healthMax=50;tr.targets={{1,3}};motion.transforms.push_back(tr);
 auto model=std::make_shared<Model>(Body());auto local=Frame(model,20,true),peer=Frame(model,21,false),npc=Frame(model,22,false);
 npc.npc=true;peer.player.health=peer.player.healthPercent=25;
 PlayerPolicyController ctl;shape::Scene scene;
 ctl.Build({local,peer,npc},local.instance.outfit,motion,{},{scope},1,100,true,&scene);
 check(scene.size()==3&&scene[0].intent.linked.at(link).value==.75f&&scene[1].intent.linked.at(link).value==.25f&&
       scene[2].intent.linked.at(link).value==.75f,"actor-specific WDP options and transform");
 State trial;trial.outfit=local.instance.outfit;trial.audition={scope,motion.shapeLibraries.at(scope).sets.at(1),{6,1},0,1,250};
 for(auto& plan:scene)plan.TryAudition(trial,100);
 check(scene[0].intent.values.at(key).release&&scene[2].intent.values.at(key).value==0,"preview applies only to the local actor");
 auto plan=scene.front();plan.intent={};plan.TryAudition(trial,300);check(plan.intent.values.empty(),"preview timeout");
 ++trial.outfitRevision;plan.TryAudition(trial,100);check(plan.intent.values.empty(),"remount cancels audition");
 auto& s=Get();s.data=LibraryDocument();
 s.directory=std::filesystem::temp_directory_path()/("WorldDiffLibrary_"+std::to_string(GetTickCount64()));
 s.configPath=s.directory/L"Settings.cfg";InitializeProfiles();
 s.loadedScopes={scope};s.profileSnapshots.clear();s.loadedFingerprints.clear();s.acceptedProfiles.clear();
 s.models={Body()};auto& doc=s.data;
 uint64_t mixed=0;
 check(CreateGroup("外套",scope,false,{{file,MaterialNameHash("cloth"),false}},mixed),"mixed owner");
 auto& outfitGroup=*Find(mixed);
 outfitGroup.working.hidden.insert({file,MaterialNameHash("cloth"),false});
 outfitGroup.working.shapes.choices[1]={6,.45f};
 check(SavePreset(outfitGroup,"短外套"),"reuse library in mixed preset");
 auto shortcut=CreateHotkey(scope,"整套");
 check(SetHotkeyTarget(shortcut,0,{1,3})&&SetHotkeyTarget(shortcut,1,{mixed,outfitGroup.selected}),"shortcut with reusable choices");
 doc.transformsEnabled=false;doc.hotkeysEnabled=true;
 check(ApplyHotkey(shortcut)&&Main(scope).working.shapes.choices.at(1).option==6,"shortcut restores shape choice");
 check(Save()&&ExportProfile(scope,"library"),"save standalone equipment file");
 auto path=s.directory/L"Templates/library.wdp";
 std::ifstream data(path,std::ios::binary);std::ostringstream raw;raw<<data.rdbuf();
 auto exported=raw.str();
 check(exported.starts_with("WorldDiffProfile 150")&&exported.find("KGDEF ")==exported.rfind("KGDEF ")&&
       exported.find(".wsk")==std::string::npos&&exported.find("WSK_")==std::string::npos,"one definition and no companion file");
 auto original=doc.shapeLibraries.at(scope);
 auto edited=original;edited.sets[1].options[4].weights[2]=.95f;
 check(SaveShapeLibrary(scope,edited,false)&&Save()&&Load()&&doc.shapeLibraries.at(scope)==edited,"definition-only edit persisted and reloaded");
 check(ApplyProfile(scope,"library.wdp")&&doc.shapeLibraries.at(scope)==original,"reimport replacement and IDs");
 auto other=Body();other.equip="pl106_0000";other.relativePath=R"(pl\f_equip\pl106_0000\body\mod\f_body106_0000)";
 s.models.push_back(other);
 check(ApplyProfile(other.equip,"library.wdp")&&doc.shapeLibraries.size()==2,"same IDs isolated across equipment scopes");
 check(doc.shapeLibraries.at(other.equip).sets.at(1).members.at(3).key.path==other.relativePath&&
       doc.shapeLibraries.at(scope).sets.at(1).members.at(3).key==key,"rebind exact key only within destination scope");
 {
  auto otherSet=doc.shapeLibraries.at(other.equip);
  otherSet.sets.at(1).options.at(4).weights.at(2)=.32f;
  check(SaveShapeLibrary(other.equip,otherSet,false),"edit a second equipment definition");
  Document mixedDoc=doc;
  for(auto& group:mixedDoc.groups){
   if(group.main)group.working.shapes.choices[1]={4,1};
   else group.working.shapes.choices.clear();
  }
  const std::string waistModel=R"(pl\f_equip\pl106_0000\wst\mod\f_wst106_0000)";
  shape::Intent combined;combined.Add(piece,mixedDoc,{},mixedDoc);
  combined.Add({3,108,208,waistModel},mixedDoc,{},mixedDoc);
  check(combined.linked.at(link).value==.75f&&combined.linked.at({3,waistModel,"Size"}).value==.32f&&
        combined.values.size()==1&&combined.values.contains(key),"same IDs on mixed body and waist have independent weights and exact pins");
  const auto savedRevision=s.documentRevision;
  check(SaveShapeLibrary(other.equip,otherSet,false)&&s.documentRevision==savedRevision,"reopening and saving unchanged definitions is a no-op");
 }
 auto removed=original;removed.sets[1].options.erase(6);
 check(ShapeReferences(doc,scope,1,6)>0&&!SaveShapeLibrary(scope,removed,false),"deleting a used option requires confirmation");
 check(SaveShapeLibrary(scope,removed,true)&&!ShapeReferences(doc,scope,1,6)&&ShapeReferences(doc,other.equip,1,6)>0,
       "unlink saved and working references only inside this library");
 check(SaveShapeLibrary(scope,{},true)&&!ShapeReferences(doc,scope,1)&&Save()&&Load()&&!doc.shapeLibraries.contains(scope),"delete library with clean round trip");
}
