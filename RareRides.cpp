#include "kerosene.h"
#include <array>
#include <chrono>
#include "garage/Worker.h"
namespace {
#include "adapters/VehicleReader.h"
const KeroseneApiV1* api;
KeroItem autoItem;
bool automatic = true;
char status[192] = "Ready";

void report(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(status, sizeof status, format, args);
    va_end(args);
    if (api->log) api->log(api->context, KEROSENE_LOG_INFO, status);
    if (api->notify) api->notify(api->context, status);
}
bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
bool car(Entity e) { return exists(e) && ENTITY::IS_ENTITY_A_VEHICLE(e); }
Ped playerPed() {
    Ped p = PLAYER::PLAYER_PED_ID();
    return exists(p) && !ENTITY::IS_ENTITY_DEAD(p) ? p : Ped{};
}
Vehicle seated(Ped p) {
    if (!p.valid() || !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return {};
    auto v = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
    return car(v) ? v : Vehicle{};
}
uint64_t model(Vehicle v) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v); }
float distanceSquared(Vector3 here, Vehicle v) {
    auto q = ENTITY::GET_ENTITY_COORDS(v, FALSE);
    const float x=here.x-q.x, y=here.y-q.y, z=here.z-q.z;
    return x*x + y*y + z*z;
}

Vehicle nearest(Ped p, float range) {
    auto here = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    range *= range;
    Vehicle winner{};
    auto consider = [&](Vehicle v) {
        if (!car(v)) return;
        float d = distanceSquared(here, v);
        if (!(d < range)) return;
        winner = v;
        range = d;
    };
    consider(PED::GET_VEHICLE_PED_IS_ENTERING(p, FALSE));
    std::array<Entity,1024> pool{};
    int n = worldGetAll(VH_WORLD_VEHICLES, pool.data(), int(pool.size()));
    for (int i=0; i<n && i<int(pool.size()); ++i) consider(pool[i]);
    return winner;
}

namespace traffic {
// Pair-specific and this frame only. Do not change the vehicle's world collision.
constexpr uint64_t pairNative = 0x7DDC3C721FC840F9ull;
constexpr size_t limit = 16; // leave room in the game's pair list for scripts
KeroItem item;
Vehicle active;
std::vector<Vehicle> nearby;
std::array<Vehicle,1024> pool;
int cursor = 0, countInPool = 0;
double refresh = 0;

void reset() {
    active = {};
    nearby.clear();
    cursor = countInPool = 0;
    refresh = 0;
}
void disable(const char* why = nullptr) {
    reset();
    api->item_set_toggle(api->context, item, 0);
    if (why) report("%s", why);
}
void toggle(void*, int32_t on) {
    if (!on) return disable("Drive Through Traffic off.");
    auto p = playerPed();
    auto v = seated(p);
    if (!v.valid() || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != p)
        return disable("Take the wheel to enable Drive Through Traffic.");
    if (!nativeExists(pairNative)) return disable("Vehicle collision control unavailable.");
    reset();
    active = v;
    api->item_set_toggle(api->context, item, 1);
    report("Drive Through Traffic on.");
}

void tick(Ped p, Vehicle v, double dt) {
    if (!active.valid()) return;
    if (active != v || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != p)
        return disable();
    auto here = ENTITY::GET_ENTITY_COORDS(v, FALSE);
    // Refresh a wider area periodically. Recheck distance and validity of the
    // shortlist every frame so fast oncoming traffic and despawns are handled.
    refresh -= dt;
    if (cursor >= countInPool && refresh <= 0) {
        int n = worldGetAll(VH_WORLD_VEHICLES, pool.data(), int(pool.size()));
        if (n < 0) return disable("Cannot read nearby vehicles. Traffic mode off.");
        countInPool = std::min(n, int(pool.size()));
        cursor = 0;
        refresh = 0.15;
    }
    struct Pair { float distance; Vehicle other; };
    std::array<Pair,limit> closest{};
    size_t count = 0;
    auto shortlist = [&](Vehicle other) {
        if (!car(other)) return false;
        float d = distanceSquared(here, other);
        if (!(d < 70.f*70.f)) return false;
        if (!(d < 28.f*28.f) || (count == limit && d >= closest.back().distance)) return true;
        auto at = std::min(count, limit - 1);
        while (at && closest[at-1].distance > d) {
            closest[at] = closest[at-1];
            --at;
        }
        closest[at] = {d, other};
        if (count < limit) ++count;
        return true;
    };
    // Keep handling known neighbours while admitting new ones in bounded slices.
    nearby.erase(std::remove_if(nearby.begin(), nearby.end(), [&](Vehicle other) {
        return !shortlist(other);
    }), nearby.end());
    const int end = std::min(cursor + 48, countInPool);
    while (cursor < end) {
        auto other = pool[cursor++];
        if (other != v && std::find(nearby.begin(), nearby.end(), other) == nearby.end()
            && shortlist(other)) nearby.push_back(other);
    }
    for (size_t i = 0; i < count; ++i) {
        auto other = closest[i].other;
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(v, other, TRUE);
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(other, v, TRUE);
    }
}
} // traffic

namespace tracking {
// Known tracker parts from Kerosene's trackers.cpp, build 1.0.2.1.
constexpr uint32_t trackerSlot = 0x8C570222;
constexpr uint32_t trackers[] = {0x8BC8BE8D, 0x3A402C7E, 0xBCD8A25F, 0x6CFDDD3E, 0x2147F71C};
bool isTracker(uint32_t id) {
    return std::find(std::begin(trackers), std::end(trackers), id) != std::end(trackers);
}
struct Watch {
    Vehicle vehicle{};
    unsigned step = 0;
    bool seen = false, confirmed = false;
    double elapsed = 0;
};
Watch watch;
constexpr double times[] = {0, 0.35, 1.5, 2, 5, 5.5};
void inspect(Vehicle v, bool last) {
    std::array<uint32_t,1024> ids;
    int n;
    uint32_t fitted = 0;
    bool slotKnown = false;
    if (!reader::listed(v, ids.data(), n))
        slotKnown = reader::fallback(v, ids.data(), n, trackerSlot, fitted);
    const bool listed = n > 0;
    bool found = false;
    for (auto id : trackers) {
        if (fitted != id && !(listed && std::find(ids.begin(), ids.begin()+n, id) != ids.begin()+n)) continue;
        found = true;
        if (!last) reader::remove(v, id);
    }
    bool unknown = (slotKnown && fitted && !isTracker(fitted)) || (!slotKnown && !listed);
    if (!found && !listed && !slotKnown && !last) {
        // Some builds can't read the component. Request only the five known parts.
        for (auto id : trackers) reader::remove(v, id);
    }
    watch.seen |= found;
    if (last && found) report("Tracker still fitted. The game may be restoring it.");
    else if (last && unknown) report("Could not verify tracker status.");
    else if (!found && !unknown && watch.seen && !watch.confirmed) {
        watch.confirmed = true;
        report("Tracker removed.");
    }
}
void tick(Vehicle v, double dt) {
    if (!automatic || !v.valid()) { watch = {}; return; }
    if (watch.vehicle != v) watch = Watch{v};
    if (watch.step >= std::size(times)) return;
    watch.elapsed += dt;
    if (watch.elapsed >= times[watch.step]) {
        ++watch.step;
        inspect(v, watch.step == std::size(times));
    }
}
void toggle(void*, int32_t on) { automatic = on != 0; watch = {}; }
} // tracking

namespace access {
struct Attempt {
    Ped player{};
    Vehicle target{};
    uint64_t key = 0;
    double left = 0;
    bool attempted = false;
    double emptyFor = 0;
};
Attempt pending;
// Leonida 0.7's Steal locked cars uses two distinct entry permissions.
// The SDK names only the first. The local v0.7 native map identifies the second.
void permit(Vehicle v) {
    VEHICLE::SET_VEHICLE_IS_CONSIDERED_BY_PLAYER(v, TRUE);
    ENTITY::_0x5A45C32091206DB5(v, TRUE);
}
int lockState(Vehicle v) { return VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v); }
bool blocked(int lock) {
    return lock == 2 || lock == 3 || lock == 8 || lock == 10 || lock == 20;
}
void logState(const char* phase, Vehicle v, uint64_t key, int before, int after) {
    util::log("entry %s model=%016llX vehicle=%llX/%llX lock=%d->%d driver=%s",
        phase, key, v.a, v.b, before, after,
        VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1).valid() ? "present" : "empty");
}
namespace nearby {
KeroItem item;
bool enabled = false;
struct Candidate {
    Vehicle v;
    uint64_t key;
    int original;
    bool warned = false;
};
std::vector<Candidate> cars;
std::array<Entity,1024> pool;
int cursor = 0, count = 0;
double scanIn = 0, updateIn = 0;
Vehicle lastDriven{}, lastIntent{};
bool poolWarning = false;

void restore(const Candidate& c) {
    // Only undo a lock we changed on the same, still-unclaimed car.
    // Never guess a former value for the two write-only permissions.
    if (blocked(c.original) && car(c.v) && model(c.v) == c.key && lockState(c.v) == 1)
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(c.v, c.original);
}
void clear(Vehicle keep = {}) {
    for (auto& c : cars) if (c.v != keep) restore(c);
    cars.clear();
    cursor = count = 0;
    scanIn = updateIn = 0;
    lastIntent = {};
}
void toggle(void*, int32_t value) {
    enabled = value != 0;
    if (!enabled) clear(seated(playerPed()));
    lastDriven = {};
    poolWarning = false;
    util::log("Steal Unstealable Cars %s", enabled ? "on" : "off");
}
void apply(Candidate& c, bool first) {
    int before = lockState(c.v);
    if (blocked(before)) {
        if (!blocked(c.original)) c.original = before;
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(c.v, 1);
    }
    permit(c.v);
    if (before == 20 || c.original == 20)
        vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, c.v, FALSE);
    if (first || (blocked(before) && !c.warned)) {
        logState(first ? "nearby" : "lock returned", c.v, c.key, before, lockState(c.v));
        c.warned = !first;
    }
}
void consider(Vehicle v, Vector3 here, bool intent) {
    if (!intent) {
        for (const auto& c : cars) if (c.v == v) return; // the maintenance pass owns it
    }
    if (!car(v) || !(distanceSquared(here,v) < (intent ? 36.f : 20.25f))) return;
    if (!intent && !(ENTITY::GET_ENTITY_SPEED(v) < 2.f)) return;
    for (auto& c : cars) if (c.v == v) {
        if (intent) apply(c, false);
        return;
    }
    auto key = model(v);
    if (!key || cars.size() >= 24) return;
    cars.push_back({v,key,lockState(v)});
    apply(cars.back(),true);
}
void tick(Ped p, Vehicle current, double dt) {
    if (!enabled) return;
    if (!p.valid() || current.valid()) {
        bool approached = false;
        for (auto& c : cars) if (c.v == current) approached = true;
        if (current.valid() && lastDriven != current && VEHICLE::GET_PED_IN_VEHICLE_SEAT(current,-1) == p) {
            auto before = lockState(current);
            if (approached) {
                vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, current, FALSE);
                vh::invoke<void>(0xEF7185CF3B34C7C6ull, current, FALSE);
                VEHICLE::SET_VEHICLE_ENGINE_ON(current, TRUE, TRUE, FALSE);
            }
            logState("driving",current,model(current),before,lockState(current));
            lastDriven = current;
        }
        if (!cars.empty() || count || lastIntent.valid()) clear(current);
        return;
    }
    lastDriven = {};
    updateIn -= dt;
    scanIn -= dt;
    // Prioritize the game's own target even if the pool doesn't expose it.
    auto intent = PED::GET_VEHICLE_PED_IS_ENTERING(p, FALSE);
    if (intent == lastIntent && (updateIn > 0 || cars.empty()) && cursor >= count && scanIn > 0) return;
    auto here = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    if (intent != lastIntent && car(intent)) {
        consider(intent, here, true);
        auto lock = lockState(intent);
        logState("entering", intent, model(intent), lock, lock);
    }
    lastIntent = intent;
    if (updateIn <= 0) {
        updateIn = 0.10;
        for (auto it = cars.begin(); it != cars.end();) {
            auto v = it->v;
            if (!car(v) || model(v) != it->key) { it = cars.erase(it); continue; }
            if (!(distanceSquared(here,v) < 36.f) || (v != intent && ENTITY::GET_ENTITY_SPEED(v) >= 2.f)) {
                restore(*it);
                it = cars.erase(it);
                continue;
            }
            apply(*it,false);
            ++it;
        }
    }
    // The meet had over 450 handles. Spread their native calls over frames.
    if (cursor >= count && scanIn <= 0) {
        int n = worldGetAll(VH_WORLD_VEHICLES, pool.data(), int(pool.size()));
        if (n < 0 && !poolWarning) util::log("entry: vehicle pool unavailable, watching entry target only");
        poolWarning = n < 0;
        count = std::clamp(n, 0, int(pool.size()));
        cursor = 0;
        scanIn = 0.30;
    }
    if (cursor < count) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(1200);
        const int end = std::min(cursor + 16, count);
        do { consider(pool[cursor++], here, false); }
        while (cursor < end && std::chrono::steady_clock::now() < until);
    }
}
} // nearby
void open(Vehicle v) {
    permit(v);
    VEHICLE::SET_VEHICLE_NOT_STEALABLE_AMBIENTLY(v, FALSE);
    VEHICLE::SET_DONT_ALLOW_PLAYER_TO_ENTER_VEHICLE_IF_LOCKED_FOR_PLAYER(v, FALSE);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED_FOR_ALL_PLAYERS(v, FALSE);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1);
    vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, v, FALSE);
    vh::invoke<void>(0xEF7185CF3B34C7C6ull, v, FALSE);
}
void startEngine(Vehicle v) {
    open(v);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
}
void take(void*) {
    pending = {};
    auto p = playerPed();
    if (!p.valid() || seated(p).valid()) return report("Stand beside the car on foot.");
    auto v = nearest(p, 6.f);
    if (!v.valid() || !model(v)) return report("No vehicle within 6 m.");
    if (!(ENTITY::GET_ENTITY_SPEED(v) < 2.f)) return report("Wait for the car to stop.");
    auto driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
    if (exists(driver) && PED::IS_PED_A_PLAYER(driver)) return report("Another player controls this car.");
    open(v);
    if (exists(driver)) TASK::TASK_LEAVE_ANY_VEHICLE(driver, 0, 0);
    pending = {p, v, model(v), 4.0, false};
    logState("take seat", v, pending.key, lockState(v), lockState(v));
}
void stop(const char* message) {
    pending = {};
    report("%s", message);
}
void tick(Ped p, Vehicle current, double dt) {
    auto v = pending.target;
    if (!v.valid()) return;
    if (p != pending.player || !car(v) || model(v) != pending.key ||
        !(distanceSquared(ENTITY::GET_ENTITY_COORDS(p, FALSE), v) < 64.f))
        return stop("Takeover canceled. Target changed or moved away.");
    auto driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
    if (driver == p && current == v) {
        startEngine(v);
        return stop("Driver seat confirmed.");
    }
    if (current.valid() && current != v) return stop("Takeover canceled.");
    if ((pending.left -= dt) <= 0)
        return stop(driver.valid() ? "Driver still seated. Try again once they exit." : "Seat blocked. Try unlocking the door again.");
    if (pending.attempted) return;
    if (driver.valid() || !(ENTITY::GET_ENTITY_SPEED(v) < 2.f)) {
        pending.emptyFor = 0;
        return;
    }
    // A scripted car may still reserve an empty seat. Give an exiting NPC
    // time to clear it, then try direct placement once and verify next tick.
    pending.emptyFor += std::min(dt, 0.1);
    if (VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1) || pending.emptyFor >= 0.5) {
        pending.attempted = true;
        open(v);
        PED::SET_PED_INTO_VEHICLE(p, v, -1);
    }
}
} // access

#include "versions.h"
#include "adapters/Capture.h"
#include "garage/Restore.h"
#include "garage/Menu.h"

void tick(void*, double dt) {
    garage::tick();
    const bool presets = versions::drawn && (api->get_state(api->context) & KEROSENE_STATE_MENU_OPEN);
    versions::drawn = false;
    if (!versions::boost.vehicle.valid() && !motor::busy() && !presets && !automatic && !access::nearby::enabled && !access::pending.target.valid() && !traffic::active.valid()) return;
    auto p = playerPed();
    auto v = seated(p);
    if (motor::busy()) versions::boost = {};
    else versions::checkBoost(p, v, dt);
    if (presets) versions::update(v, dt);
    traffic::tick(p, v, dt);
    access::nearby::tick(p, v, dt);
    access::tick(p, v, dt);
    motor::tick(p,v,dt);
    tracking::tick(v, dt);
}
void turnOff(void*, const KeroEventV1*) {
    access::pending = {};
    versions::boost = {};
    motor::cancel();
    traffic::disable();
    access::nearby::toggle(nullptr,0);
    api->item_set_toggle(api->context, access::nearby::item, 0);
    tracking::toggle(nullptr, 0);
    api->item_set_toggle(api->context, autoItem, 0);
}
void lastMessage(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", status); }
} // namespace

// Log adapter for the local Darner-aware Kerosene vehicle reader.
void util::log(const char* format, ...) {
    if (!api) return;
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    if (api->log) api->log(api->context, KEROSENE_LOG_INFO, text);
}

KEROSENE_ADDON_MANIFEST("local.rare-rides", "Rare Rides", "2.3.0", 2);
extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = 1;
    out->abi_minor = 2;
    snprintf(out->id, sizeof out->id, "local.rare-rides");
    snprintf(out->name, sizeof out->name, "Rare Rides");
    snprintf(out->version, sizeof out->version, "2.3.0");
    return KEROSENE_OK;
}
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* a) {
    if (!a || !KEROSENE_API_HAS(a,model_key) || a->abi_major != 1 || a->abi_minor < 2 ||
        !a->register_tick || !a->menu_create || !a->add_action || !a->add_toggle || !a->item_set_toggle ||
        !a->subscribe || !a->add_info || !a->model_key || !a->get_state || !a->add_link || !a->menu_clear || !a->add_header)
        return KEROSENE_UNSUPPORTED_ABI;
    static_assert(KEROSENE_GAME_BUILD==rr::build, "Verify the reader before supporting another build.");
    if (a->game_build != rr::build) return KEROSENE_ERROR;
    api = a;
    reader::bind();
    reader::history = {};
    auto c = a->context;
    auto page = a->menu_create(c, "Rare Rides");
    if (!page) return KEROSENE_ERROR;
    motor::reset();
    garage::init(page);
    auto failed=[](){ garage::shutdown(); api=nullptr; return KEROSENE_ERROR; };
    if (!versions::init(page)) return failed();
    a->add_header(c,page,"");
    tracking::toggle(nullptr, 1);
    access::pending = {};
    access::nearby::item = a->add_toggle(c, page, "Steal Unstealable Cars",
        "Walk up to a stopped car and use the usual enter button. Some scripted cars may still refuse.", 0, access::nearby::toggle, nullptr);
    autoItem = a->add_toggle(c, page, "Remove Trackers on Entry", "Checks every car you enter for 5.5 seconds without changing paint or kit.", 1, tracking::toggle, nullptr);
    traffic::reset();
    traffic::item = a->add_toggle(c, page, "Drive Through Traffic",
        "Ignore nearby vehicles while driving. Turns off when you leave the driver seat.", 0, traffic::toggle, nullptr);
    if (!autoItem || !traffic::item || !access::nearby::item) return failed();
    if (a->item_set_saved) a->item_set_saved(c, access::nearby::item, 1);
    if (a->item_set_saved) a->item_set_saved(c, autoItem, 1);
    a->add_action(c, page, "Take Driver Seat", "Fallback for a blocked door. Stand closest to the stopped car. Asks the driver to exit and tries an empty seat.", access::take, nullptr);
    a->add_header(c,page,"");
    a->add_info(c, page, "Last Result", "Entry details are recorded in ViceHook.log.", lastMessage, nullptr);
    if (!a->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, turnOff, nullptr)) return failed();
    if (a->register_tick(c, tick, nullptr)!=KEROSENE_OK) return failed();
    return KEROSENE_OK;
}
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown() {
    garage::shutdown();
    if (access::nearby::enabled) access::nearby::toggle(nullptr,0);
    access::pending = {};
    traffic::reset();
    api = nullptr;
}
}
