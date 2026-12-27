// Stand-ins for the ViceHook calls used by the addon. No game or running hook required.
#include "core.h"
#define __declspec(attribute)
#include "main.h"
#undef __declspec
#define RR_SIMULATION
#include "RareRides.cpp"
#include <cassert>
#include <iostream>

namespace mock {
uint64_t id, args[32], result[2], mine, driver, removed, opened, warp, leave;
int used;
uint32_t applied, state, boostCalls;
bool boostFitted;
uint64_t vehicleKey=42;
uint64_t presets[8]={0,0,4,0,0,0x123400001234ull,0x691E2C3B};
std::vector<std::pair<KeroActionFn,void*>> actions;
bool present = true, supported = true, shown = false, failPool = false, reserved = false;
Vehicle hitch{};
bool failHitch{};
std::vector<uint64_t> secured;
int scans = 0, numCars = 2;
std::vector<std::pair<uint64_t,uint64_t>> pairs;
KeroToggleFn menuTraffic;
uint32_t tracker = tracking::trackers[0];
KeroTickFn frame;
KeroToggleFn menuSteal;
KeroActionFn menuTake;
int locks[100]{}, considered[100]{}, permitted[100]{};
uint64_t intent=0, moving=0;
int engineStarts=0;
bool garageMode=false, readerOK=true, fitOK=true, occupied=false;
uint32_t kitId=0x2F249BB7, passengers=0;
std::vector<uint32_t> parts;
std::map<uint32_t,uint32_t> slots;
int washes{}, repairs{}, lists{};
uint64_t erasedCar{}, worldDeleted{}, otherDriver{};
int claimed{}, removeCalls{};
}
BOOL nativeExists(uint64_t id) { assert(mock::garageMode || id == traffic::pairNative || id==versions::fitPart || id==versions::possible || id==versions::apply); return mock::supported; }
int calls=0,inspections=0;
void nativeInit(uint64_t id) { ++calls; mock::id = id; mock::used = 0; }
void nativePush64(uint64_t x) { assert(mock::used<32); mock::args[mock::used++] = x; }
uint64_t* nativeCall() {
    using namespace mock;
    result[0] = result[1] = 0;
    auto a = args[0];
    switch(id) {
        case 0x613CF8BE307985DCull:
            *reinterpret_cast<Vehicle*>(args[2])=hitch;
            result[0]=hitch.valid(); break;
        case 0x7423906E9A963923ull: if (!failHitch) hitch={args[2],args[3]}; break;
        case 0x54F86920946442C7ull:
            assert(args[2]==hitch.a && args[3]==hitch.b);
            secured.push_back(a); break;
        case 0x6B68FAC1EAB5C3ADull:
            result[0]=a==5 || std::find(secured.begin(),secured.end(),a)!=secured.end(); break;
        case 0xB3C37BDC65DCFB59ull: result[0]=a==6; break;
        case 0xD3651963B68394E5ull: {
            Vector3 local{0,a==3?-5.f:1.f,1.f,0};
            memcpy(result,&local,sizeof local); break;
        }
        case 0x4F1ED7B7E7660CD7ull: {
            Vector3 world{1,4,3,0};
            memcpy(result,&world,sizeof world); break;
        }
        case 0x6471F11FF69D8A77ull: result[0] = 1; break;
        case 0xD1F0E9882BD42914ull: result[0] = a && (a != 2 || present) && a!=erasedCar; break;
        case 0xA03313B33C26950Bull: result[0] = a >= 2 && a < 100; break;
        case 0xE2DA35F466854298ull: result[0] = mine != 0; break;
        case 0xE5D157829F6B52FEull: result[0] = mine; result[1]=garageMode && mine>10?867:0; break;
        case 0x6DEF2C9A2589560Cull: result[0] = vehicleKey; break;
        case versions::possible: assert(used==3); *reinterpret_cast<uint64_t*>(args[2]) = reinterpret_cast<uint64_t>(presets); break;
        case versions::fitPart:
            assert(applied && a==mine && used==4 && args[2]==versions::nitrous && !args[3]);
            boostFitted=true; ++boostCalls; break;
        case versions::apply: assert(used==3); applied = uint32_t(args[2]); break;
        case 0x7DDC3C721FC840F9ull:
            assert(used == 5 && args[4] == TRUE && a != args[2]);
            assert(a == mine || args[2] == mine);
            pairs.emplace_back(a,args[2]); break;
        case 0xF6BAC47309907DF6ull:
        case 0xB7EC78A51FA7F137ull: assert(false); break;
        case 0x6C660BB25792A0F9ull: {
            Vector3 q{float(a-1),0,0,0};
            memcpy(result, &q, sizeof q);
            break;
        }
        case 0xBC7CEFEA7DA35C12ull: result[0]=occupied; break;
        case reader::partSlotNative:
            result[0] = a==0x58B554BC?rr::dirt:a==12?11:a==14?13:a==0x6840FEC1?0x9BBFB64C:0;
            break;
        case 0x8832864DA60C0E9Aull: result[0]=passengers; break;
        case 0x562E51A9867EED7Dull: ++repairs; break;
        case 0x116EA2F58A73CB9Full: ++washes; break;
        case 0x8F49AC9944BF22DDull: result[0] = garageMode?(a==mine?1:otherDriver):driver; break;
        case 0xF7D1A79123E63D77ull:
            assert(garageMode && !mine && !passengers && a==2);
            ++claimed; break;
        case 0x73B58F071DF56F62ull: {
            Entity* v=reinterpret_cast<Entity*>(a);
            assert(garageMode && claimed && !mine && !passengers && v->a==2 && !v->b);
            erasedCar=worldDeleted=v->a; *v={}; ++removeCalls; break;
        }
        case 0x42E65B68B32C7387ull: assert(false); break;
        case 0x355B131B1FAD3E4Eull: result[0] = !driver && !reserved; break;
        case 0x27C85A0306D96E51ull: result[0]=intent; break;
        case 0x5ACC207E04945AEFull: if (a==moving) result[0]=0x41200000; break;
        case 0xB0DB962C379802EBull: result[0]=locks[a]; break;
        case 0xF8A2AA2669087595ull: opened=a; locks[a]=int(args[2]); break;
        case 0x93A7DA1AAB7FF2C7ull: assert(args[2]==1); ++considered[a]; break;
        case 0x5A45C32091206DB5ull: assert(args[2]==1); ++permitted[a]; break;
        case 0x3465D18749B305EBull: ++engineStarts; break;
        case 0xC090DDB8AFB2AB20ull: leave = a; break;
        case 0x61E3F9C208A4F29Dull:
            if (garageMode) { assert(args[4]==UINT64_MAX || args[4]==UINT32_MAX); mine=args[2]; }
            else assert(!driver);
            warp = args[2]; break;
    }
    return result;
}
int worldGetAll(int kind, Entity* out, int cap) {
    assert(kind == VH_WORLD_VEHICLES && cap >= 2);
    ++mock::scans;
    if (mock::failPool) return -1;
    assert(cap > mock::numCars);
    for (int i = 0; i < mock::numCars; ++i) out[i] = {uint64_t(mock::numCars + 1 - i)};
    return mock::numCars;
}
int getVehicleParts(Vehicle, uint32_t* ids, int) {
    ++mock::lists;
    if (mock::garageMode) {
        std::copy(mock::parts.begin(),mock::parts.end(),ids); return int(mock::parts.size());
    }
    if (mock::boostFitted) { ids[0]=versions::nitrous; return 1; }
    ids[0] = 22; ids[1] = mock::tracker;
    return mock::tracker ? 2 : 1;
}
BOOL removeVehiclePart(Vehicle v, uint32_t id) {
    if (mock::garageMode) {
        auto& p=mock::parts;
        p.erase(std::remove(p.begin(),p.end(),id),p.end());
        for (auto& kv : mock::slots) if (kv.second==id) kv.second=0;
        return TRUE;
    }
    assert(tracking::isTracker(id));
    mock::removed = v.a;
    mock::tracker = 0;
    return TRUE;
}
namespace vmods {
uint32_t kit(const Info&) { return mock::garageMode?mock::kitId:1; }
bool slotList(const Info&, std::vector<uint32_t>* out) {
    if (!mock::garageMode) return false;
    for (auto& kv:mock::slots) out->push_back(kv.first);
    return true;
}
bool inspect(const Entity&, Info*) { ++inspections; return mock::readerOK; }
bool parts(const Info&, std::vector<Part>* p) { *p = {{0,22},{0,mock::tracker}}; return true; }
bool slot(const Info&, uint32_t s, uint32_t* id) {
    if (mock::garageMode) { if (!mock::slots.count(s)) return false; *id=mock::slots.at(s); return true; }
    *id = s == tracking::trackerSlot ? mock::tracker : 0;
    return true;
}
}
BOOL addVehiclePart(Vehicle v, uint32_t part) {
    if (!mock::garageMode) return FALSE;
    uint32_t slot=reader::partSlot(part);
    if (slot) {
        if (mock::slots[slot]) removeVehiclePart(v,mock::slots[slot]);
        mock::slots[slot]=part;
    }
    mock::parts.push_back(part);
    return TRUE;
}
int vehicleModFits(Vehicle, uint32_t) { return mock::fitOK?-1:0; }
#include "tests/Integration.h"
int main() {
    std::cout << std::unitbuf;
    using namespace mock;
    KeroseneApiV1 a{};
    a.size = sizeof a; a.abi_major = 1; a.abi_minor = 3;
    a.menu_create = [](void*,const char*) { return 1u; };
    a.add_toggle = [](void*,KeroMenu,const char* label,const char*,int32_t on,KeroToggleFn fn,void*) {
        if (std::string(label) == "Steal Unstealable Cars") {assert(!on); menuSteal=fn; return 3u;}
        if (std::string(label) == "Drive Through Traffic") { assert(!on); menuTraffic = fn; return 2u; }
        return 1u;
    };
    a.item_set_toggle = [](void*,KeroItem item,int32_t value) {
        if (item == 2) shown = value != 0;
        return 0;
    };
    a.item_set_saved = [](void*,KeroItem,int32_t){return 0;};
    a.get_state = [](void*){return state;};
    a.model_key = [](void*,const char*) -> uint64_t {return 99;};
    a.add_link = [](void*,KeroMenu,const char*,const char*,KeroMenu){return 1u;};
    a.add_header = [](void*,KeroMenu,const char*){return 1u;};
    a.menu_clear = [](void*,KeroMenu){actions.clear();return 0;};
    a.add_action = [](void*,KeroMenu,const char* name,const char*,KeroActionFn fn,void* data) {
        if (fn==versions::selectPreset) { actions.emplace_back(fn,data); return 1u; }
        if (fn==versions::cancel || fn==versions::confirm || fn==versions::refresh) return 1u;
        assert(std::string(name) == "Take Driver Seat"); menuTake=fn; return 1u;
    };
    a.add_info = [](void*,KeroMenu,const char*,const char*,KeroTextFn,void*){return 1u;};
    // Leave all shortcut APIs null. Menu-only initialization must work.
    a.register_tick = [](void*,KeroTickFn fn,void*){frame=fn;return 0;};
    a.subscribe = [](void*,uint32_t,KeroEventFn,void*){return 1;};
    a.notify = [](void*,const char* s){std::cout << s << '\n';};
    a.log = [](void*,int32_t,const char*){};
    assert(kerosene_addon_init(&a) == KEROSENE_ERROR);
    a.game_build = KEROSENE_GAME_BUILD;
    assert(kerosene_addon_init(&a) == KEROSENE_OK && frame && menuTake && menuSteal);
    assert(menuTraffic && !shown && !traffic::active.valid());
    menuTraffic(nullptr,!shown); assert(!shown); // on foot
    mine = 3;
    menuTraffic(nullptr,!shown); assert(!shown); // passenger
    frame(nullptr,0.01); assert(removed==3);
    frame(nullptr,0.5); tracker=tracking::trackers[3]; removed=0;
    frame(nullptr,1.1); assert(removed==3);
    mine=2; tracker=tracking::trackers[2]; frame(nullptr,0.01); assert(removed==2);
    tracking::toggle(nullptr,0); tracker=tracking::trackers[1]; frame(nullptr,1); assert(tracker);
    mine=0; locks[2]=20; locks[3]=1; numCars=6; moving=4; locks[4]=3;
    frame(nullptr,0.1); assert(!opened && !scans);
    menuSteal(nullptr,1); frame(nullptr,0.1);
    assert(locks[2]==1 && locks[4]==3 && considered[2] && permitted[2]);
    assert(considered[3] && permitted[3] && !permitted[4] && !permitted[6]);
    assert(!warp && !leave && !engineStarts);
    locks[2]=20; frame(nullptr,0.11); assert(locks[2]==1);
    menuSteal(nullptr,0); assert(locks[2]==20);
    int oldCount=permitted[2]; frame(nullptr,0.2); assert(permitted[2]==oldCount);
    numCars=2; moving=0; locks[3]=8; menuSteal(nullptr,1); frame(nullptr,0.1);
    mine=2; driver=1; frame(nullptr,0.1); frame(nullptr,0.1);
    assert(locks[2]==1 && locks[3]==8 && engineStarts==1);
    mine=0; driver=0; failPool=true; intent=3;
    frame(nullptr,0.1); assert(locks[3]==1);
    turnOff(nullptr,nullptr); assert(locks[3]==8 && !access::nearby::enabled);
    failPool=false; intent=0;
    menuSteal(nullptr,1); frame(nullptr,0.1); locks[3]=10;
    menuSteal(nullptr,0); assert(locks[3]==10);
    driver=4; menuTake(nullptr); frame(nullptr,0.1); assert(leave==4 && !warp);
    present=false; frame(nullptr,0.1); assert(!warp && !access::pending.target.valid());
    present=true; menuTake(nullptr); frame(nullptr,4.1); assert(!warp && !access::pending.target.valid());
    menuTake(nullptr); driver=0; frame(nullptr,0.1); assert(warp==2);
    mine=2; driver=1; frame(nullptr,0.1); assert(!access::pending.target.valid());
    mine=driver=warp=0; reserved=true; menuTake(nullptr);
    for (int i=0;i<4;++i) frame(nullptr,0.1);
    assert(!warp);
    driver=4; frame(nullptr,0.1); driver=0;
    frame(nullptr,0.1); assert(!warp);
    for (int i=0;i<4;++i) frame(nullptr,0.1);
    assert(warp==2);
    mine=2; driver=1; frame(nullptr,0.1); assert(!access::pending.target.valid());
    // With automatic trackers switched off, traffic still runs on its own.
    pairs.clear(); scans=0;
    frame(nullptr,0.01); assert(!scans && pairs.empty());
    supported=false; menuTraffic(nullptr,!shown); assert(!shown);
    supported=true; menuTraffic(nullptr,!shown); assert(shown);
    frame(nullptr,0.01);
    assert(scans==1 && pairs.size()==2 && pairs[0].first==2 && pairs[0].second==3);
    assert(pairs[1].first==3 && pairs[1].second==2);
    frame(nullptr,0.01); assert(scans==1 && pairs.size()==4);
    menuTraffic(nullptr,!shown); assert(!shown); frame(nullptr,0.20); assert(pairs.size()==4);
    menuTraffic(nullptr,1); assert(shown);
    numCars=45; pairs.clear(); frame(nullptr,0.01);
    assert(pairs.size()==2*traffic::limit);
    for (size_t i=0; i<traffic::limit; ++i) assert(pairs[i*2].second==3+i);
    driver=4; frame(nullptr,0.01); assert(!shown);
    numCars=2; mine=3; driver=1; pairs.clear();
    menuTraffic(nullptr,!shown); frame(nullptr,0.01); assert(pairs.size()==2);
    present=false; frame(nullptr,0.01); assert(pairs.size()==2);
    present=true; mine=2; frame(nullptr,0.01); assert(!shown);
    menuTraffic(nullptr,!shown); mine=0; frame(nullptr,0.01); assert(!shown);
    mine=2; failPool=true; menuTraffic(nullptr,!shown); frame(nullptr,0.01); assert(!shown);
    failPool=false; menuTraffic(nullptr,!shown); turnOff(nullptr,nullptr); assert(!shown);
    state=KEROSENE_STATE_MENU_OPEN; supported=true; mine=2; driver=4;
    versions::drawn=true; frame(nullptr,1); assert(actions.size()==1);
    auto action=actions.front();
    action.first(action.second); assert(!applied);
    driver=1; mine=3; action.first(action.second); assert(!applied);
    mine=2; action.first(action.second); assert(applied==0x1234);
    assert(boostCalls==1);
    boostFitted=false; // simulate a late preset replacing the boost part
    state=0; frame(nullptr,0.25); assert(boostCalls==2 && boostFitted);
    frame(nullptr,0.4); frame(nullptr,0.4);
    assert(boostCalls==2 && !versions::boost.vehicle.valid());
    state=KEROSENE_STATE_MENU_OPEN;
    vehicleKey=0xE72C86983FEF4C16ull; versions::drawn=true; frame(nullptr,1);
    assert(actions.size()==11); // ten Lowline presets plus one unique live discovery
    // Render every catalog model and check the union with the mock live result.
    size_t catalogRows=0, modelCount=0;
    uint64_t previousKey=0;
    for (const auto& entry : versions::catalog) {
        if (entry.key==previousKey) continue;
        previousKey=vehicleKey=entry.key;
        ++modelCount;
        versions::drawn=true; frame(nullptr,1);
        size_t count=0;
        for (const auto& row : versions::catalog) if (row.key==vehicleKey) {
            assert(row.title[0] && row.hash);
            assert(uintptr_t(actions.at(count++).second)==row.hash);
        }
        assert(actions.size()==count+1 && uintptr_t(actions.back().second)==0x1234);
        catalogRows+=count;
    }
    assert(modelCount==327 && catalogRows==3879);
    vehicleKey=0xE72C86983FEF4C16ull; versions::drawn=true; frame(nullptr,1);
    auto choose = [](uint32_t presetId) {
        for (auto a : actions) if (uintptr_t(a.second)==presetId) { a.first(a.second); return; }
        assert(false);
    };
    choose(0x25A217E7); assert(applied==0x25A217E7);
    vehicleKey=0xD13C87879EDBAE35ull; versions::drawn=true; frame(nullptr,1);
    choose(0x71FA6E48); assert(applied==0x71FA6E48); // Capri Musician
    for (uint32_t presetId : {0x526BC3A0u,0x6459677Bu,0x691E2C3Bu}) {
        vehicleKey=presetId==0x691E2C3B ? 0xC5DFEB180225A12Aull : 0xBD6121AD56729DC4ull;
        versions::drawn=true; frame(nullptr,1);
        applied=0; auto beforeBoost=boostCalls;
        choose(presetId); assert(!applied && versions::pending==presetId);
        versions::cancel(nullptr);
        auto data=reinterpret_cast<void*>(uintptr_t(presetId));
        versions::confirm(data); assert(!applied);
        choose(presetId); mine=3; versions::confirm(data); assert(!applied);
        mine=2; choose(presetId); versions::confirm(data);
        assert(boostCalls==beforeBoost+1);
        assert(applied==presetId && !versions::pending && !reader::safePreset(presetId));
    }
    boostFitted=false; auto lastBoost=boostCalls;
    mine=0; versions::drawn=true; frame(nullptr,1); assert(actions.empty());
    assert(lastBoost==boostCalls && !versions::boost.vehicle.valid());
    tracking::toggle(nullptr,1);
    tracker=0; mine=2; calls=inspections=0;
    for(int k=0;k<600;++k) frame(nullptr,1./60);
    std::cout<<"Menu, seated for 600 ticks: "<<calls<<" native calls, "<<inspections<<" reader inspections\n";
    assert(calls<=4200 && !inspections);
    state=0; menuSteal(nullptr,1); mine=0; numCars=90; calls=0; scans=0;
    int peak=0;
    for(int k=0;k<600;++k) {int c=calls;frame(nullptr,1./60);peak=std::max(peak,calls-c);}
    std::cout<<"Walking for 600 ticks (90 vehicles): "<<calls<<" native calls, peak "<<peak<<", "<<scans<<" scans\n";
    assert(peak<120);
    mine=2; menuTraffic(nullptr,!shown); kerosene_addon_shutdown(); assert(!traffic::active.valid());
    try { integration::run(a); } catch (const std::exception& ex) {std::cerr << ex.what() << "\n"; return 1;}
    std::cout << "PASS. Vehicle presets, menu-only, nearby entry, lock restoration, tracker removal, vehicle pairs, driver-only mode, toggle and cleanup.\n";
}
