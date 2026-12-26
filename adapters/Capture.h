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
rr::Record capture() {
    auto v=seated(playerPed());
    rr::require(v.valid(),"Sit in the vehicle to save first.");
    rr::Record r;
    r.key=model(v);
    rr::require(r.key!=0,"Cannot identify this vehicle.");
    auto m=reader::match(r.key);
    r.model=m?m->name:rr::hex(r.key,16);
    r.display=m?m->display:r.model;
    r.name=r.display;
    auto snapshot=reader::snapshot(v);
    rr::require(!snapshot.fitted.empty() && car(v) && model(v)==r.key,"Cannot read fitted parts. Nothing saved.");
    r.kit=snapshot.kit;
    r.preset=reader::knownPreset(v,r.key);
    r.complete=snapshot.complete;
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
} // namespace motor
