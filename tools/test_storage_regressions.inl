// Uses the same in-memory player and filesystem fixtures as test_storage.cpp.
template<class Check>
static void CheckDraftAndRuntime(const fs::path& root,Check Require){
    auto& s=Get();
    std::string a="pl105_0000",b="pl106_0000";
    std::array<Model,5> ma={MakeModel(a,"helm"),MakeModel(a,"body"),MakeModel(a,"arm"),MakeModel(a,"wst"),MakeModel(a,"leg")};
    LiveFixture live(ma);
    auto current=live.snapshot, next=current;next.savePreview=true;
    auto file=[&]{return s.directory/L"Presets/pl105_0000.wdp";};
    auto start=[&](const char* label){
        ResetPlayerPolicies();Reset(root/label);s.trackingPlayer=true;Follow(current);
        Require(s.outfit.ready,"initial activation");
    };

    start("tab");
    SetEquipmentHeight(a,{true,73});
    Require(Save()&&LoadEquipmentProfile(a),"height only profile");
    auto old=Read(file());EnsureTransformMode(s.data,a);
    Write(file(),old+"\n");TickProfiles();Follow(next);
    Require(s.outfit.ready&&!s.outfitChanging&&CanEditScope(a)&&Read(file())==old+"\n","viewing conditions cannot cause a conflict");
    for(bool note:{false,true}){
        start(note?"note":"height");
        if(note)Require(SetMeshNote(s.models[1],0,"only note"),"add note");
        else SetEquipmentHeight(a,{true,73});
        Require(Save(),"single option");
        auto external=Read(file())+"\n";
        if(note)Require(SetMeshNote(s.models[1],0,""),"clear note");
        else SetEquipmentHeight(a,{});
        Write(file(),external);
        for(int i=0;i<3;i++){s.profileAttempts.clear();TickProfiles();}
        Require(s.data.meshDisplay.empty()&&GetEquipmentHeight(a)==EquipmentHeight{}&&s.dirty,"last cleared option stays cleared");
        Require(!Save()&&s.conflict&&Read(file())==external,"clear conflicts without overwrite");
        Require(ResolveProfileConflict(true)&&!s.conflict,"recover after clear");
    }
    // Two health conditions with a third rule that cannot match this player.
    start("tie");
    auto& tieGroup=Main(a);
    Require(SavePreset(tieGroup,"wide")&&SavePreset(tieGroup,"narrow"),"two presets");
    TransformRule high,low,other;
    high.id=s.data.nextId++;high.scope=a;high.name="75";
    high.condition.kind=ConditionKind::Health;high.condition.healthMax=75;
    high.targets={{tieGroup.id,tieGroup.presets[0].id}};
    low=high;low.id=s.data.nextId++;low.name="25";low.condition.healthMax=25;
    low.targets={{tieGroup.id,tieGroup.presets[1].id}};
    other=high;other.id=s.data.nextId++;other.name="draw";
    other.condition={ConditionKind::WeaponState,1};
    auto& mode=EnsureTransformMode(s.data,a);
    mode.enabled=true;mode.parallel=true;mode.categories[0]=mode.categories[4]=true;
    mode.priorities[0]=mode.priorities[4]=1;
    PlayerSnapshot player;player.entity=42;player.healthPercent=10;player.lmt=1;
    auto third=other;third.id=s.data.nextId++;third.name="unmatched LongSword";
    third.condition={ConditionKind::LongSword,1};
    mode.categories[1]=true;mode.priorities[1]=1;
    auto winner=[&](std::vector<TransformRule> v){
        s.data.transforms=v;
        for(auto& r:v)Require(ValidateTransform(r,s.data),"invalid rule");
        TransformRuntime rt;EvaluateTransforms(s.data,rt,player);
        return rt.activePresets.at(tieGroup.id).rule==low.id?25:75;
    };

    Require(winner({high,low})==25&&winner({high,other,low})==25&&winner({high,low,other})==25&&
            winner({other,high,third,low})==25,"unmatched conditions never displace tighter health threshold");
    // A motion-only profile, with the same material names after a geometry update.
    Reset(root/"motion");s.trackingPlayer=true;s.gameRoot=s.directory/"game";
    auto animated=ma;
    for(int i=0;i<3;i++){
        auto& mesh=animated[1].meshes[i];
        mesh.groupId=uint16_t(30+i%2);memcpy(mesh.raw.data()+4,&mesh.groupId,2);
    }
    LiveFixture originalMotion(animated);
    auto bodyOnly=[](const LiveFixture& f){
        OutfitSnapshot snapshot;snapshot.ready=true;snapshot.entity=f.snapshot.entity;
        snapshot.paths[1]=f.snapshot.paths[1];snapshot.resources[1]=f.snapshot.resources[1];snapshot.contexts[1]=f.snapshot.contexts[1];return snapshot;
    };
    // Only the file's presence is used by PlanStockMotion. Model data comes from LiveFixture.
    Write(s.gameRoot/"nativePC"/PathUtf8(animated[1].relativePath+".mod3"),"marker");
    Follow(bodyOnly(originalMotion));
    auto plan=PlanStockMotion(a);
    Require(ApplyStockMotion(plan,StockMotionAction::Generate),"generate");
    auto& motion=s.data.groups.back();
    Require(motion.MeshScoped()&&SavePreset(motion,"custom")&&Save(),"custom motion preset");
    old=Read(file());

    auto& mesh=animated[1].meshes[0];mesh.vertexCount++;memcpy(mesh.raw.data()+2,&mesh.vertexCount,2);
    LiveFixture newMotion(animated);
    Follow(bodyOnly(newMotion));

    Require(!s.mismatchedScopes.contains(a)&&Read(file())==old&&PlanStockMotion(a).generated&&
            s.data.groups.back().presets.back().name=="custom","same Group IDs keep motion presets without rewriting after geometry edits");
    mesh.groupId=31;memcpy(mesh.raw.data()+4,&mesh.groupId,2);
    LiveFixture changedId(animated);
    Follow(bodyOnly(changedId));
    Require(s.mismatchedScopes.contains(a)&&Read(file())==old,"a changed Group ID still protects the original motion preset");
    Follow(bodyOnly(originalMotion));
    Require(!s.mismatchedScopes.contains(a)&&s.data.groups.size()==2&&s.data.transforms.size()==2&&
            s.data.groups.back().presets.back().name=="custom","original motion definitions recover on old model");
    start("zero");
    Write(file(),"");SetEquipmentHeight(a,{true,73});
    Require(!Save()&&s.conflict&&fs::file_size(file())==0,"preserve zero byte external file");
    Require(!ResolveProfileConflict(true)&&s.conflict&&GetEquipmentHeight(a).tenthsCm==73,"partial external file never consumes draft");
    start("reuse");
    auto& body=s.models.at(1);
    SetVisible(Main(a),{body.relativePath,0,true},false);Require(Save(),"save old mesh mask");
    LiveFixture replacement(ma);auto& part=replacement.parts[1];
    unsigned short material=1;
    memcpy(part.meshes.data()+6,&material,2);
    LiveFixture::Ptr(live.parts[1].resource,0xc8,(uintptr_t)part.meshes.data());
    FollowPlayerOutfit({});Follow(next); // Model resource address is reused after a gap
    Model actual;Require(ReadRuntimeModel(next.resources[1],next.paths[1],actual),"fresh table");
    UpdatePlayerPolicies();
    auto policy=renderPolicies.load();auto* p=policy->Find(next.contexts[1]);

    Require(s.outfit.ready&&s.models[1].meshes[0].materialId==1&&StableModelStamp(s.models[1])==StableModelStamp(actual)&&
            s.mismatchedScopes.contains(a)&&p&&p->materials[0]==1&&!p->hidden[0],"reuse revalidates editor and policy together");
    LiveFixture::Ptr(live.parts[1].resource,0xc8,(uintptr_t)live.parts[1].meshes.data());
    start("in-place");
    memcpy(live.parts[1].meshes.data()+6,&material,2);
    s.lastModelCheck=GetTickCount()-1100;
    Follow(current);
    Require(s.outfit.ready&&s.models[1].meshes[0].materialId==1,"periodic check detects in-place table mutation");
    material=0;memcpy(live.parts[1].meshes.data()+6,&material,2);
    start("limits");auto& mainGroup=Main(a);

    for(int i=0;i<2048;i++)if(!SavePreset(mainGroup,"item"+std::to_string(i)))throw std::runtime_error("preset limit too low");
    Require(!SavePreset(mainGroup,"excess")&&Save()&&LoadEquipmentProfile(a)&&Main(a).presets.size()==2048,"writer and reader agree at capacity");
    const auto mainId=Main(a).id;
    auto complete=Read(file());
    const auto cut=complete.rfind('\n',complete.size()-2);
    Require(cut!=std::string::npos,"cut point");
    Write(file(),complete.substr(0,cut+1));
    Require(!LoadEquipmentProfile(a)&&s.blockedScopes.contains(a),"reject truncation on a complete record boundary");
    auto legacy=complete;
    const auto position=legacy.find(" ROWS ");
    legacy.erase(position,legacy.find('\n',position)-position);
    legacy+="PRESET "+std::to_string(mainId)+" 990000 \"legacy-extra\"\n";
    Write(file(),legacy);
    Require(LoadEquipmentProfile(a)&&Main(a).presets.size()==2049&&Save()&&Read(file())==legacy,
            "legacy extra preset remains readable and unchanged");
    start("absent");
    SetEquipmentHeight(a,{true,53});
    {
        auto shared=std::make_unique<SharedState>();
        s.live=shared.get();
        s.dirtyAt=GetTickCount()-500;
        Tick();
        s.live=nullptr;
    }
    Require(s.outfitChanging&&!s.outfit.ready&&!s.dirty&&Read(file()).find("HEIGHT 1 53")!=std::string::npos,
            "autosave retains the last accepted model while no actor is available");
    start("poll");
    SetEquipmentHeight(a,{true,71});
    Require(Save(),"prepare external edit");
    auto updated=Read(file());
    const auto at=updated.find("HEIGHT 1 71");
    updated.replace(at,11,"HEIGHT 1 72");
    Write(file(),updated);
    s.profileAttempts.clear();TickProfiles();
    Require(GetEquipmentHeight(a).tenthsCm==71,"one observation is not stable");
    s.profileAttempts.clear();TickProfiles();
    Require(GetEquipmentHeight(a).tenthsCm==72,"second observation accepts external edit");
    start("search");
    Configure(s.models[1]);Require(ExportProfile(a,"test.wdp"),"export search fixture");
    auto results=BeginProfileSearch(a).get();
    Require(results.size()==1&&results.front().strong,"async snapshot matches");
    auto path=s.directory/"Templates/test.wdp";
    Write(path,Read(path)+"\n");
    Require(!ApplyUniqueProfile(a,results)&&!fs::exists(file()),"reject template replaced during scan");
    Require(Save(),"save before template conflict");
    const auto changed=Read(file())+"\n";
    Write(file(),changed);
    Require(!ApplyProfile(a,"test.wdp")&&s.conflict&&Read(file())==changed,"manual import cannot replace external changes");
}
