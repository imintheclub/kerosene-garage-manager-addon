namespace versions {
using reader::possible;
using reader::apply;
struct Named { uint64_t key; const char* title; uint32_t hash; };
constexpr Named catalog[] = {
#include "versions.inc"
};
KeroMenu page;
Vehicle target;
uint64_t key;
uint32_t kit;
bool dirty;
double wait;
std::vector<uint32_t> choices;

// ABI 1.2 has no "current page" query. A drawn live row requests work on the next tick.
bool drawn;
size_t offset=0;
constexpr size_t perPage=100;
void visible(void*, char* out, uint32_t cap) {
    drawn = true;
    snprintf(out, cap, "%zu", choices.size());
}
void refresh(void*) { dirty = true; wait = 0; drawn=true; }
static_assert(std::size(catalog) == 3879);
uint32_t pending;

// The same boost part and fitting call as Kerosene's vehicle shop.
// Presets can replace parts after dispatch. Recheck outside the menu too.
constexpr uint32_t nitrous = 0x587B20F4u;
constexpr uint64_t fitPart = 0xF8D9720AB9633C40ull;
struct BoostJob {
    Vehicle vehicle{};
    uint64_t modelKey{};
    double delay{};
    unsigned checks{};
} boost;
void fitBoost(Vehicle v) {
    vh::invoke<void>(fitPart, v, uint64_t(nitrous), uint64_t(0));
}
void checkBoost(Ped p, Vehicle v, double dt) {
    if (!boost.vehicle.valid()) return;
    if (v != boost.vehicle || !v.valid() || model(v) != boost.modelKey ||
        VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1) != p) {
        boost = {};
        return;
    }
    if ((boost.delay -= dt) > 0) return;
    uint32_t parts[1024];
    int count=0;
    const bool listed=reader::listed(v,parts,count);
    const bool found=listed && std::find(parts,parts+count,nitrous)!=parts+count;
    if (++boost.checks >= 3) {
        boost = {};
        if (!found) report("Preset requested. Could not verify nitrous on this vehicle.");
        return;
    }
    if (!found && nativeExists(fitPart)) fitBoost(v);
    boost.delay=0.35;
}
void render();
void cancel(void*) { pending = 0; render(); }
void request(void* data, bool confirmed) {
    auto p = playerPed();
    auto v = seated(p);
    auto hash = uint32_t(reinterpret_cast<uintptr_t>(data));
    if (!v.valid() || v != target || model(v) != key ||
        std::find(choices.begin(), choices.end(), hash) == choices.end())
        return report("Vehicle changed. Reopen Vehicle Presets.");
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != p) return report("Take the driver seat first.");
    if (!reader::safePreset(hash) && !confirmed) {
        pending = hash;
        return render();
    }
    if (!nativeExists(apply)) return report("Preset application unavailable.");
    vh::invoke<void>(apply, v, uint64_t(hash));
    reader::remember(v, key, hash);
    tracking::watch = {};
    dirty = true;
    wait = 0.5;
    boost = {};
    if (!nativeExists(fitPart)) return report("Requested preset %08X. Nitrous fitting unavailable.", hash);
    fitBoost(v);
    boost = {v, key, 0.2, 0};
    report("Requested preset %08X with nitrous.", hash);
}
void selectPreset(void* data) { request(data, false); }
void confirm(void* data) {
    if (!pending || pending != uint32_t(reinterpret_cast<uintptr_t>(data))) return;
    pending = 0;
    request(data, true);
    render();
}
void pageChanged(void*,int32_t value) {
    offset=size_t(value-1)*perPage;
    render();
}
void render() {
    auto c=api->context;
    api->menu_clear(c, page);
    api->add_info(c, page, "Available presets", "Current vehicle", visible, nullptr);
    if (!key) {
        api->add_header(c, page, target.valid() ? "Vehicle model unavailable" : "Get in a vehicle");
        return;
    }
    char label[112];
    if (pending) {
        api->add_header(c, page, "Warning: removes vehicle body");
        api->add_action(c, page, "Cancel", "Keep the current build.", cancel, nullptr);
        for (const auto& row : catalog) if (row.key == key && row.hash == pending) {
            snprintf(label, sizeof label, "Apply anyway: %s", row.title);
            api->add_action(c, page, label, "May leave only wheels, lights and equipment. Save your build first.",
                            confirm, reinterpret_cast<void*>(uintptr_t(pending)));
            break;
        }
        return;
    }
    if (choices.empty()) api->add_header(c, page, "No presets found");
    if (choices.size()>perPage && api->add_int) {
        auto pages=int((choices.size()+perPage-1)/perPage);
        api->add_int(c,page,"Page","More presets.",int(offset/perPage)+1,1,pages,1,"%d",pageChanged,nullptr);
    }
    unsigned index = unsigned(offset);
    for (size_t i=offset; i<std::min(choices.size(),offset+perPage); ++i) {
        auto h=choices[i];
        const char* title = nullptr;
        for (auto& row : catalog) if (row.key == key && row.hash == h) title = row.title;
        const bool warning = !reader::safePreset(h);
        if (warning) snprintf(label, sizeof label, "[Bodyless] %s  %08X", title, h);
        else if (title) snprintf(label, sizeof label, "%s  %08X", title, h);
        else snprintf(label, sizeof label, "Preset %02u  %08X", ++index, h);
        api->add_action(c, page, label, warning ? "Warning: removes the vehicle body. Select to review." : "Apply to your car. This can replace custom parts and paint. Save your build first.",
                        selectPreset, reinterpret_cast<void*>(uintptr_t(h)));
    }
    api->add_action(c, page, "Refresh", "Look for more presets on the current kit.", refresh, nullptr);
}
void update(Vehicle v, double dt) {
    if (!dirty && target == v && !v.valid()) return;
    if (target == v && (wait -= dt) > 0) return;
    wait = 0.5;
    uint64_t current = v.valid() ? model(v) : 0;
    uint32_t fitted = v.valid() ? reader::kit(v) : 0;
    if (v == target && current == key && !dirty && fitted == kit) return;
    pending = 0;
    if (v != target || current != key) { choices.clear(); offset=0; }
    target = v; key = current; kit = fitted; dirty = false;
    if (!key) return render();
    // Retain earlier kits on this vehicle so a service conversion can be reversed.
    auto add = [](uint32_t hash) {
        if (!hash) return;
        if (std::find(choices.begin(), choices.end(), hash) == choices.end()) choices.push_back(hash);
    };
    for (auto& row : catalog) if (row.key == key) add(row.hash);
    // Only admit bodyless IDs via their verified model rows above.
    for (auto h : reader::query(v)) if (reader::safePreset(h)) add(h);
    render();
}
bool init(KeroMenu parent) {
    auto c = api->context;
    page = api->menu_create(c, "Vehicle Presets");
    if (!page || !api->add_link(c, parent, "Vehicle Presets", "Browse builds for your current vehicle.", page)) return false;
    pending = 0;
    boost = {};
    choices.clear(); target = {}; key = 0;
    offset=0;
    refresh(nullptr);
    drawn=false;
    return api->add_info(c, page, "Available presets", "Checking this vehicle.", visible, nullptr) != 0;
}
} // versions
