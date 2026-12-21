// Only preset spawns are assembled off the visible spawn point. Like the
// vehicle magazine, keep this vehicle static and collision-free during setup.
struct PresetStage {
    Vehicle car;
    Vector3 destination;
    bool active=false;
    void begin(){
        active=true;
        ENTITY::FREEZE_ENTITY_POSITION(car,TRUE);
        ENTITY::SET_ENTITY_VISIBLE(car,FALSE);
        ENTITY::SET_ENTITY_COLLISION(car,FALSE,FALSE,FALSE);
        ENTITY::SET_ENTITY_INVINCIBLE(car,TRUE);
    }
    void reveal(){
        if(!active||!game::exists(car))return;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car,destination,FALSE,FALSE,FALSE,-1.f);
        ENTITY::SET_ENTITY_COLLISION(car,TRUE,TRUE,FALSE);
        ENTITY::SET_ENTITY_INVINCIBLE(car,FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(car,FALSE);
        ENTITY::SET_ENTITY_VISIBLE(car,TRUE);
        active=false;
    }
    ~PresetStage(){reveal();}
};
static uint32_t wantedKit(uint64_t key,uint32_t preset){
    auto m=models::find(models::VEHICLES,key);
    if(m)for(const auto& kit:vshop::kitsOf(m->name))
        if(std::find(kit.presets.begin(),kit.presets.end(),preset)!=kit.presets.end())return kit.kit;
    return 0;
}
static std::vector<uint32_t> stagedParts(const Vehicle& v,uint32_t& kit){
    vmods::Info info{};
    std::vector<vmods::Part> parts;
    if(!vmods::inspect(v,&info)||!vmods::parts(info,&parts))return {};
    kit=vmods::kit(info);
    std::vector<uint32_t> ids;
    for(const auto& p:parts)if(p.hash)ids.push_back(p.hash);
    std::sort(ids.begin(),ids.end());
    return ids;
}
static bool readyPreset(const Vehicle& v,uint64_t key,uint32_t preset,uint32_t oldKit,const std::vector<uint32_t>& before){
    const uint32_t wanted=wantedKit(key,preset);
    std::vector<uint32_t> last;
    int stable=0;
    uint32_t previous=0;
    for(int frame=1;frame<=40;++frame){
        WAIT(0);
        if(!game::exists(v))return false;
        uint32_t kit=0;
        auto ids=stagedParts(v,kit);
        if(wanted&&wanted!=kit){stable=0;continue;}
        auto has=[&](uint32_t item){return std::binary_search(ids.begin(),ids.end(),item);};
        if(ids.empty()||((preset==0x526BC3A0||preset==0x6459677B)&&!has(0xD4F4F125))||
           (preset==0x691E2C3B&&!has(0x5CB36189)&&!has(0xF4594156))){stable=0;continue;}
        stable=(kit==previous&&ids==last)?stable+1:1;
        last.swap(ids);previous=kit;
        // Same-kit paint can leave the part list untouched. Give it extra
        // streaming time without claiming a visual match from an unchanged list.
        const bool changed=!before.empty()&&(kit!=oldKit||last!=before);
        if(frame>=(changed?8:24)&&stable>=5){
            util::log("preset staged %08X kit=%08X items=%zu stable=%d frames=%d changed=%d",preset,kit,last.size(),stable,frame,int(changed));
            return true;
        }
    }
    util::log("preset %08X not confirmed before timeout, expected kit=%08X",preset,wanted);
    return false;
}
