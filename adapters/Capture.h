#pragma once
namespace reader {
struct Model {
    uint64_t key;
    const char* name;
    const char* display;
    uint32_t kit, firstPreset;
};
constexpr Model catalog[] = {
#include "../build/Models.inc"
};
const Model* match(uint64_t key,uint32_t wanted=0) {
    for (const auto& m : catalog) if (m.key==key && (!wanted || m.kit==wanted)) return &m;
    return nullptr;
}
constexpr uint64_t partSlotNative=0xAC7E989CA0303B7Aull;
bool excluded(uint32_t part) {
    static constexpr uint32_t ids[]={
#include "../build/Excluded.inc"
    };
    return std::binary_search(std::begin(ids),std::end(ids),part);
}
uint32_t partSlot(uint32_t id) {
    static std::unordered_map<uint32_t,uint32_t> cache;
    auto it=cache.find(id);
    if (it!=cache.end()) return it->second;
    if (!nativeExists(partSlotNative)) return 0;
    auto slot=vh::invoke<uint32_t>(partSlotNative,uint64_t(id));
    if (slot && slot!=id && cache.size()<50000) cache.emplace(id,slot);
    return slot==id ? 0 : slot;
}
bool skipSlot(uint32_t s) { return s==rr::dirt || s==rr::damage; }
struct Snapshot {
    std::map<uint32_t,uint32_t> slots;
    std::vector<uint32_t> fitted;
    uint32_t kit{};
    bool complete{};
    bool has(uint32_t part) const {
        return std::find(fitted.begin(),fitted.end(),part)!=fitted.end();
    }
    uint32_t value(uint32_t slot) const {
        auto it=slots.find(slot);
        return it==slots.end()?0:it->second;
    }
};
Snapshot snapshot(Vehicle v) {
    Snapshot result;
    std::array<uint32_t,1024> ids;
    int n;
    bool ok=listed(v,ids.data(),n);
    vmods::Info info{};
    const bool inspected=vmods::inspect(v,&info);
    if (!ok && inspected) {
        std::vector<vmods::Part> fallbackParts;
        if (vmods::parts(info,&fallbackParts) && !fallbackParts.empty() && fallbackParts.size()<=ids.size()) {
            n=0;
            for (auto p : fallbackParts) ids[n++]=p.hash;
            ok=true;
        }
    }
    std::vector<uint32_t> names;
    if (inspected) result.kit=vmods::kit(info);
    bool mapped=inspected && vmods::slotList(info,&names) && !names.empty();
    result.complete=ok && mapped && names.size()<512 && result.kit;
    if (mapped) for (auto slot : names) {
        if (skipSlot(slot)) continue;
        uint32_t id{};
        if (!slot || !vmods::slot(info,slot,&id) || id==slot || excluded(id)) {result.complete=false; continue;}
        result.slots.emplace(slot,id);
    }
    // Some forced items show in the list even when the direct slot read
    // returns zero. Keep them as fitted, never as an instruction to remove.
    if (ok) for (int i=0;i<n;++i) {
        auto part=ids[i];
        if (!part || excluded(part) || result.has(part)) continue;
        auto slot=partSlot(part);
        if (skipSlot(slot)) continue;
        result.fitted.push_back(part);
        auto it=result.slots.find(slot);
        if (it!=result.slots.end() && !it->second) it->second=part;
    }
    for (auto [slot,part] : result.slots) if (part && !result.has(part)) {
        result.complete=false;
        result.fitted.push_back(part);
    }
    return result;
}
} // namespace reader

namespace motor {
bool saveRig=false;
bool hasTrailerQuery() { return nativeExists(0x613CF8BE307985DCull); }
Vehicle trailerOf(Vehicle v) {
    alignas(16) Vehicle trailer{};
    return VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(v,reinterpret_cast<Any>(&trailer)) ? trailer : Vehicle{};
}
rr::Record captureOne(Vehicle v,bool child=false) {
    rr::Record r;
    r.key=model(v);
    rr::require(r.key!=0,"Cannot identify this vehicle.");
    auto m=reader::match(r.key);
    r.model=m?m->name:rr::hex(r.key,16);
    r.display=m?m->display:r.model;
    r.name=r.display;
    auto snapshot=reader::snapshot(v);
    rr::require((child || !snapshot.fitted.empty()) && car(v) && model(v)==r.key,"Cannot read fitted parts. Nothing saved.");
    r.kit=snapshot.kit;
    r.preset=reader::knownPreset(v,r.key);
    r.complete=snapshot.complete && !snapshot.fitted.empty();
    std::set<uint32_t> explicitParts;
    if (!snapshot.slots.empty()) {
        r.slots.emplace();
        for (auto [slot,part] : snapshot.slots) {
            if (part && !explicitParts.insert(part).second) {r.complete=false; continue;}
            r.slots->emplace(slot,part);
        }
    }
    for (auto part : snapshot.fitted) if (!explicitParts.count(part)) r.loose.push_back(part);
    r.partCount=r.count();
    return r;
}
rr::Record capture() {
    auto tow=seated(playerPed());
    rr::require(tow.valid(),"Sit in the vehicle to save first.");
    auto r=captureOne(tow);
    if (!saveRig) return r;
    rr::require(hasTrailerQuery(),"Trailer detection unavailable.");
    auto trailer=trailerOf(tow);
    if (!trailer.valid()) return r;
    rr::require(trailer!=tow && car(trailer),"Cannot identify trailer.");
    for (auto id:{0xD3651963B68394E5ull,0x3CD34B701F635079ull,0x6B68FAC1EAB5C3ADull,0xB3C37BDC65DCFB59ull})
        rr::require(nativeExists(id),"Cargo detection unavailable.");
    auto add=[&](Vehicle v,Vehicle parent,Vector3 offset) {
        rr::require(r.rig.size()<rr::maxRig,"Too many cargo vehicles.");
        auto c=captureOne(v,true);
        c.id=rr::guid();
        c.created=c.modified=rr::now();
        c.name=c.model;
        c.x=offset.x; c.y=offset.y; c.z=offset.z;
        auto a=ENTITY::GET_ENTITY_ROTATION(v,2), b=ENTITY::GET_ENTITY_ROTATION(parent,2);
        c.pitch=a.x-b.x; c.roll=a.y-b.y; c.yaw=std::remainder(a.z-b.z,6.2831853f);
        r.complete=r.complete && c.complete;
        r.rig.push_back(std::move(c));
    };
    auto center=ENTITY::GET_ENTITY_COORDS(trailer,FALSE);
    add(trailer,tow,ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(tow,center));
    std::vector<Entity> pool(2048);
    int n=worldGetAll(VH_WORLD_VEHICLES,pool.data(),int(pool.size()));
    rr::require(n>0 && n<int(pool.size()),"Cannot scan trailer cargo.");
    for (int i=0;i<n;++i) {
        auto v=pool[i];
        if (v==tow || v==trailer || !car(v) || distanceSquared(center,v)>1600.f) continue;
        auto offset=ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(trailer,ENTITY::GET_ENTITY_COORDS(v,FALSE));
        // A loose load must touch the deck and be above its centerline.
        if (ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(v,trailer) ||
            (std::abs(offset.x)<=1.55f && offset.z>0 && ENTITY::IS_ENTITY_TOUCHING_ENTITY(v,trailer)))
            add(v,trailer,offset);
    }
    rr::require(trailerOf(tow)==trailer,"Trailer changed. Save again.");
    return r;
}
rr::string loadLabel(const rr::Record& r) {
    if (r.rig.empty()) return "Vehicle only";
    return "Trailer + "+std::to_string(r.rig.size()-1)+" cargo vehicle(s)";
}
} // namespace motor
