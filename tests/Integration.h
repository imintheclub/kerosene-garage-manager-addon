#pragma once
namespace integration {
using namespace mock;
using std::string;
struct Row {
    string label;
    void* data{};
    KeroActionFn action{};
    KeroIntFn value{};
    KeroStringFn text{};
};
std::map<KeroMenu,std::vector<Row>> rows;
std::vector<string> pages;
std::vector<uint64_t> deleted;
int spawnCode{},spawns{},peakRows{};
int temporaryErrors{}, deleteAttempts{};
bool refuseOwnership{};
bool inJob{};
KeroJobFn job{};
void* token{};
DWORD mainThread;
unsigned add(KeroMenu page,Row row) {
    assert(GetCurrentThreadId()==mainThread);
    rows[page].push_back(std::move(row));
    peakRows=std::max(peakRows,int(rows[page].size()));
    assert(peakRows<=128);
    return unsigned(rows[page].size());
}
Row find(string label,unsigned page=2) {
    for (auto& r:rows.at(page)) if (r.label==label) return r;
    std::cerr<<"Missing row "<<label<<" in view "<<int(garage::ui.view)<<"\n";
    for (auto& r:rows.at(page)) std::cerr<<"  "<<r.label<<"\n";
    assert(false); return {};
}
void pump() {
    for (int i=0;i<4000;++i) {
        frame(nullptr,0.02);
        if (!garage::ui.pending && !garage::ui.redraw) return;
        Sleep(1);
    }
    assert(false);
}
void click(string label,unsigned page=2) {
    auto row=find(label,page);
    assert(row.action); row.action(row.data); pump();
}
void typeText(string label,string value) {
    auto row=find(label); assert(row.text); row.text(row.data,value.c_str()); pump();
}
void setValue(string label,int n,unsigned page=2) {
    auto row=find(label,page); assert(row.value); row.value(row.data,n); pump();
}
void complete() {
    for(int i=0;i<500 && (job || motor::busy());++i) {
        if (job) { auto fn=job; job=nullptr; inJob=true; fn(token); inJob=false; }
        if (motor::busy()) frame(nullptr,0.05);
    }
    assert(!motor::busy());
}
void setup(KeroseneApiV1& a) {
    mainThread=GetCurrentThreadId();
    a.abi_minor=2;
    a.size=uint32_t(offsetof(KeroseneApiV1,get_workshop_info));
    a.menu_create=[](void*,const char* label) {
        pages.push_back(label); assert(pages.size()<=32); return unsigned(pages.size());
    };
    a.menu_clear=[](void*,KeroMenu p){ rows[p].clear(); return 0; };
    a.add_action=[](void*,KeroMenu p,const char* label,const char*,KeroActionFn fn,void* ptr) {
        return add(p,{label,ptr,fn});
    };
    a.add_link=[](void*,KeroMenu p,const char* label,const char*,KeroMenu){return add(p,{label});};
    a.add_header=[](void*,KeroMenu p,const char* label){return add(p,{label});};
    a.add_info=[](void*,KeroMenu p,const char* label,const char*,KeroTextFn,void*){return add(p,{label});};
    a.add_toggle=[](void*,KeroMenu p,const char* label,const char*,int32_t,KeroToggleFn fn,void* ptr) {
        return add(p,{label,ptr,nullptr,fn});
    };
    a.add_int=[](void*,KeroMenu p,const char* label,const char*,int32_t,int32_t,int32_t,int32_t,const char*,KeroIntFn fn,void* ptr){
        return add(p,{label,ptr,nullptr,fn});
    };
    a.add_list=[](void*,KeroMenu p,const char* label,const char*,const char* const*,uint32_t n,int32_t,KeroIntFn fn,void* ptr){
        assert(n<=128); return add(p,{label,ptr,nullptr,fn});
    };
    a.add_text_input=[](void*,KeroMenu p,const char* label,const char*,const char*,const char*,KeroStringFn fn,void* ptr) {
        return add(p,{label,ptr,nullptr,nullptr,fn});
    };
    a.item_set_saved=[](void*,KeroItem,int32_t){return 0;};
    a.model_key=[](void*,const char* name)->uint64_t {return string(name)=="cometretro"?0xD13C87879EDBAE35ull:99;};
    a.get_player_position=[](void*,float* pos) {pos[0]=1; pos[1]=2; pos[2]=3; pos[3]=0; return 0;};
    a.post_job=[](void*,const char*,KeroJobFn fn,void* data) {
        assert(!job); job=fn; token=data; return 0;
    };
    a.spawn_vehicle=[](void*,uint64_t key,float x,float y,float z,float h,uint64_t* out) {
        assert(inJob && (x==1 || (x==9 && !motor::work.record.rig.empty())) && y>=2 && z>=3 && h==0 && key==vehicleKey);
        if (spawnCode) return spawnCode;
        ++spawns; out[0]=uint64_t(10+spawns); out[1]=867;
        slots={{11,0},{13,14},{0x9BBFB64C,0},{rr::dirt,0x58B554BC}};
        parts={14,0x58B554BC};
        return 0;
    };
    a.delete_spawned=[](void*,const uint64_t* handle)->int32_t {
        assert(handle[0]!=mine && !passengers);
        ++deleteAttempts;
        if (*handle==2 || refuseOwnership) return KEROSENE_BAD_HANDLE;
        assert(handle[1]==867 && (!mine || mine==warp) && handle[0]>10);
        if (temporaryErrors>0) {--temporaryErrors; return KEROSENE_ERROR;}
        erasedCar=*handle;
        deleted.push_back(*handle); return KEROSENE_OK;
    };
}
void run(KeroseneApiV1& a) {
    setup(a);
    garageMode=true;
    mine=2; driver=0; present=true; vehicleKey=0xD13C87879EDBAE35ull;
    state=KEROSENE_STATE_MENU_OPEN;
    const auto base=rr::fs::canonical("build");
    auto tmp=base/rr::wide("rr-ui-"+rr::guid());
    garage::testHome=tmp;
    a.size=offsetof(KeroseneApiV1,model_key);
    assert(kerosene_addon_init(&a)==KEROSENE_UNSUPPORTED_ABI);
    a.size=offsetof(KeroseneApiV1,get_workshop_info);
    assert(kerosene_addon_init(&a)==KEROSENE_OK);
    pump();
    assert(pages.size()==4 && rows[1][0].label=="Garage Manager" && rows[1][1].label=="Vehicle Presets");
    assert(!garage::ui.manage && motor::replace);
    tracking::toggle(nullptr,0);
    parts={12,23,0x58B554BC}; slots={{11,12},{13,0},{rr::dirt,0x58B554BC}};
    auto r=motor::capture();
    assert(r.complete && r.display=="Comet (1988)" && r.slots->size()==2 && !r.slots->at(13));
    assert(r.loose==std::vector<uint32_t>{23} && r.count()==2);
    readerOK=false;
    auto partial=motor::capture(); assert(!partial.complete && !partial.slots && partial.loose.size()==2);
    readerOK=true;
    typeText("Create Folder","Cars");
    click("Cars  >");
    click("Save Current Vehicle");
    typeText("Vehicle Name","Green");
    click("Save");
    assert(garage::ui.page.total==1);
    auto savedId=garage::ui.page.vehicles[0].id;
    click("Save Current Vehicle"); typeText("Vehicle Name","green"); click("Save");
    assert(garage::ui.view==garage::View::Confirm); click("Cancel"); click("Cancel");
    setValue("Manage Mode",1);
    click("Green  >"); click("Add to Favorites");
    click("Green  >"); typeText("Rename","Forest");
    click("Forest  >"); click("Copy To  >"); click("Garage");
    click("Forest  >"); click("Update Saved Vehicle"); click("Confirm");
    assert(garage::ui.page.vehicles[0].id==savedId && garage::ui.page.vehicles[0].favorite);
    click("Parent Folder"); click("Favorites  >");
    assert(garage::ui.page.total==2);
    click("Forest  >"); click("Delete"); click("Cancel");
    parts={14}; slots={{11,0},{13,14}};
    click("Apply to Current Vehicle"); click("Confirm"); complete();
    assert(slots[11]==12 && slots[13]==0 && parts.size()==2 && spawns==0 && !repairs && !washes);
    vehicleKey=999; click("Apply to Current Vehicle"); assert(!motor::busy());
    vehicleKey=r.key;
    click("Back to Garage"); setValue("Manage Mode",0);
    typeText("Search","foREs");
    assert(garage::ui.page.total==2);
    setValue("Search In",1);
    assert(garage::ui.page.total==1 && !job && !spawns);
    const auto stale=find("Forest");
    auto realPage=garage::ui.page;
    auto& full=garage::ui.page;
    full.query.text.clear(); full.query.dir=""; full.pages=250; full.total=10000;
    full.folders.resize(40,{"Cars",100});
    auto example=full.vehicles[0];
    full.vehicles.resize(40,example);
    auto before=std::chrono::steady_clock::now();
    for (int i=0;i<1000;++i) garage::render();
    auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count();
    assert(garage::callbacks.size()>=80 && garage::callbacks.size()<100 && pages.size()==4);
    assert(find("Page").value && !job && !spawns);
    garage::ui.page=realPage;
    garage::render();
    versions::choices.resize(500,123);
    versions::key=r.key;
    versions::render();
    assert(rows[4].size()==103);
    setValue("Page",5,4); assert(versions::offset==400 && rows[4].size()==103);
    versions::choices.clear(); versions::key=0; versions::offset=0;
    stale.action(stale.data); assert(!garage::ui.pending);
    click("Forest"); assert(job && !spawns);
    click("Forest"); assert(job && !spawns); complete();
    assert(mine==11 && repairs==1 && washes==1 && deleted.empty() && slots[11]==12 && slots[13]==0);
    assert(garage::ui.page.query.text=="foREs" && garage::ui.page.query.dir=="Favorites");
    occupied=true; click("Forest"); complete();
    assert(mine==11 && spawns==1 && deleted.empty()); occupied=false;
    spawnCode=KEROSENE_LIMIT; click("Forest"); complete(); assert(mine==11 && deleted.empty());
    spawnCode=KEROSENE_ERROR; click("Forest"); complete(); assert(mine==11 && deleted.empty());
    spawnCode=0; click("Forest"); complete(); assert(mine==12 && deleted==std::vector<uint64_t>{11});
    passengers=1; click("Forest"); complete(); assert(mine==13 && deleted.size()==1); passengers=0;
    setValue("Replace Previous Spawn",0,3); click("Forest"); complete(); assert(mine==14 && deleted.size()==1);
    setValue("Replace Previous Spawn",1,3); fitOK=false;
    click("Forest"); complete();
    assert(mine==15 && deleted.size()==2 && deleted.back()==14 && string(status).find("Partial restore")!=string::npos);
    assert(string(status).find("Previous removed")!=string::npos);
    fitOK=true;
    auto post=a.post_job;
    a.post_job=[](void*,const char*,KeroJobFn,void*) -> int32_t {return KEROSENE_QUEUE_FULL;};
    click("Forest"); assert(!job && !motor::busy() && mine==15);
    a.post_job=post;
    auto spawn=a.spawn_vehicle; a.spawn_vehicle=nullptr;
    click("Forest"); assert(!job && !motor::busy()); a.spawn_vehicle=spawn;
    auto bad=r; bad.gameBuild=42; motor::start(bad); assert(!job);
    motor::start(r,{2}); assert(!motor::busy());
    temporaryErrors=2;
    click("Clear Search"); click("BRG Comet '88 Widebody"); complete();
    assert(slots[0x9BBFB64C]==0x6840FEC1 && mine==16 && deleted.back()==15 && !temporaryErrors);
    auto original=mine;
    mine=2; present=true; motor::start(r,seated(playerPed())); present=false;
    frame(nullptr,0.05); assert(!motor::busy()); present=true; mine=original;
    auto old=reader::sdk;
    reader::sdk.list=nullptr; readerOK=false;
    bool rejected=false;
    try { motor::capture(); } catch(...) {rejected=true;}
    assert(rejected); reader::sdk=old; readerOK=true;
    auto preset=r;
    preset.preset=0x1234;
    applied=0;
    motor::start(preset,seated(playerPed())); complete();
    assert(applied==0x1234 && reader::knownPreset(seated(playerPed()),vehicleKey)==0x1234);
    preset.preset=0x691E2C3B;
    motor::start(preset,seated(playerPed())); complete();
    assert(applied==0x1234 && string(status).find("preset")!=string::npos);
    click("Forest"); turnOff(nullptr,nullptr); complete(); assert(mine==16);
    // The exact incident: one loose part fails verification after successful entry.
    auto loose=r;
    loose.slots.reset();loose.complete=false;loose.loose={23};loose.partCount=1;
    fitOK=false; motor::start(loose); complete(); fitOK=true;
    assert(mine==17 && deleted.back()==16 && string(status).find("0 slots, 1 loose")!=string::npos);
    const auto removedCount=deleted.size();
    refuseOwnership=true;
    click("Forest"); complete();
    assert(mine==18 && deleted.size()==removedCount && !claimed && !removeCalls);
    refuseOwnership=false;
    assert(string(status).find("ownership unconfirmed")!=string::npos);
    int tries=deleteAttempts;
    temporaryErrors=8; click("Forest"); complete();
    assert(mine==19 && deleted.size()==removedCount && deleteAttempts-tries==5 && !claimed);
    temporaryErrors=0;
    auto ask=[] {click("Delete Current Vehicle");assert(garage::ui.view==garage::View::Confirm);};
    leave=0;ask();click("Cancel");assert(!motor::busy() && !leave);
    ask();mine=2;click("Confirm");assert(!motor::busy() && !leave);
    ask();++vehicleKey;click("Confirm");--vehicleKey;assert(!motor::busy() && !leave);
    moving=2;ask();click("Confirm");moving=0;assert(!motor::busy() && !leave);
    passengers=1;ask();click("Confirm");passengers=0;assert(!motor::busy() && !leave);
    ask();click("Confirm");assert(motor::busy() && leave==1 && !claimed);
    complete();assert(!claimed && mine==2); // exit timeout
    ask();click("Confirm");mine=0;otherDriver=4;complete();otherDriver=0;
    assert(!claimed && !removeCalls);
    mine=2;ask();click("Confirm");mine=0;frame(nullptr,0.05);mine=19;complete();
    assert(!claimed && !removeCalls); // entered a different car
    ask();click("Confirm");mine=0;frame(nullptr,0.05);passengers=1;complete();passengers=0;
    assert(!claimed && !removeCalls && deleted.size()==removedCount);
    mine=19;
    ask();click("Confirm");mine=0;complete();
    assert(deleted.back()==19 && !motor::previous.vehicle.valid() && !claimed);
    click("Delete Current Vehicle");assert(!motor::busy() && garage::ui.view==garage::View::Browser);
    mine=2;ask();click("Confirm");mine=0;complete();
    assert(claimed==1 && removeCalls==1 && worldDeleted==2);
    assert(string(status).find("Garage unchanged")!=string::npos);
    assert(garage::ui.page.total==2);
    std::cout<<"PASS partial spawn replacement, bounded retries, ownership, manual world and owned cleanup, cancellation and exit guards.\n";
    click("Forest"); assert(job);
    kerosene_addon_shutdown(); complete(); assert(!mine);
    rows.clear(); pages.clear();
    static KeroHotkeyFn shortcut;
    a.size=sizeof(a); a.abi_minor=3;
    a.register_hotkey=[](void*,const KeroHotkeyDescV1* desc) {
        assert(desc->pad==(KEROSENE_PAD_R3|KEROSENE_PAD_LEFT));
        assert(desc->flags==(KEROSENE_HOTKEY_IN_VEHICLE|KEROSENE_HOTKEY_KEEP_FROM_GAME));
        shortcut=desc->callback; return 1u;
    };
    assert(kerosene_addon_init(&a)==KEROSENE_OK); pump();
    assert(!garage::ui.manage && garage::ui.page.total==1);
    click("Refresh Garage",3);
    assert(!garage::ui.pending);
    assert(shortcut);
    click("Favorites  >");
    state=0; mine=3; vehicleKey=0xD13C87879EDBAE35ull; parts={12,23}; slots={{11,12},{13,0}};
    shortcut(nullptr,1,KEROSENE_HOTKEY_REPEATED); assert(!garage::ui.pending);
    shortcut(nullptr,1,KEROSENE_HOTKEY_DOWN); pump();
    shortcut(nullptr,1,KEROSENE_HOTKEY_DOWN); pump();
    assert(garage::ui.page.query.dir=="Favorites");
    assert(rr::fs::exists(tmp/"Garage"/"Comet (1988).rrcar"));
    assert(rr::fs::exists(tmp/"Garage"/"Comet (1988) (2).rrcar"));
    std::cout<<"PASS quick save from Favorites to root with unique names.\n";
    hitch={4,0}; numCars=6;
    assert(!motor::saveRig && motor::capture().rig.empty());
    setValue("Save Trailer and Cargo",1,3);
    auto rig=motor::capture();
    assert(rig.rig.size()==3 && rig.rig.front().y==-5 && rig.rig.back().z==1);
    shortcut(nullptr,1,KEROSENE_HOTKEY_DOWN); pump();
    {
        rr::Store disk(tmp);
        disk.scan();
        auto entry=disk.collision("","Comet (1988) (3)");
        assert(entry && disk.load(*entry).rig.size()==3);
    }
    rig.id=rr::guid();
    auto saved=rr::encode(rig);
    auto loaded=rr::decode(saved);
    assert(loaded.rig.size()==3 && loaded.rig[2].loose==rig.rig[2].loose && loaded.rig[0].y==-5);
    rig.rig[1].z=100;
    bool poseRejected=false;
    try {rr::decode(rr::encode(rig));} catch(const std::exception&) {poseRejected=true;}
    assert(poseRejected);
    hitch={};
    assert(motor::capture().rig.empty());
    setValue("Save Trailer and Cargo",0,3);
    int spawnBase=spawns;
    motor::start(loaded); complete();
    assert(spawns==spawnBase+4 && mine==uint64_t(spawnBase+11) && secured.size()==2 && hitch.a==mine+1);
    assert(motor::previousMembers.size()==3);
    failHitch=true;
    auto oldCount=deleted.size();
    motor::start(loaded); complete();
    assert(mine==uint64_t(spawnBase+11) && deleted.size()==oldCount+2 && motor::previousMembers.size()==3);
    failHitch=false;
    loaded.rig.clear();
    motor::start(loaded); complete();
    assert(motor::previousMembers.empty() && deleted.back()==uint64_t(spawnBase+11));
    std::cout<<"PASS trailer toggle, cargo detection, transforms, restore, driver and replacement.\n";
    kerosene_addon_shutdown();
    assert(tmp.parent_path()==base && tmp.filename().u8string().find("rr-ui-")==0);
    rr::fs::remove_all(tmp);
    std::cout<<"PASS garage integration, 1000 menu rebuilds in "<<elapsed<<" ms, peak "<<peakRows<<" rows, 4 pages.\n";
}
} // namespace integration
