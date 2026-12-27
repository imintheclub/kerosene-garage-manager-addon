#pragma once
namespace motor {
enum class Stage { Idle, Queued, Init, Kit, Slots, Loose, Verify, Seat, ExitForDeletion };
struct Owned { Vehicle vehicle{}; uint64_t key{}; };
struct Request {
    rr::Record root;
    std::vector<Owned> members;
    bool rigPartial{};
    Stage stage{};
    Ped player{};
    Vehicle original{}, target{};
    rr::Record record;
    bool applying{}, presetFailed{}, kitFailed{}, seatRequested{};
    int frames{}, retries{}, missedSlots{}, missedParts{}, cleanupAttempts{};
    bool revisited{};
    double timeout{}, settle{};
    std::vector<std::pair<uint32_t,uint32_t>> changes;
    size_t cursor{};
};
Request work;
std::vector<Owned> previousMembers;
Owned previous;
bool replace=true;
uintptr_t ticket=0;
bool busy() { return work.stage!=Stage::Idle; }
void cancel() { ++ticket; work={}; }
void reset() { cancel(); previous={}; previousMembers.clear(); replace=true; saveRig=false; }
bool occupancyAvailable();
int deleteOwned(Vehicle);
bool emptyOwned(Owned o) {
    return car(o.vehicle) && model(o.vehicle)==o.key && occupancyAvailable() &&
        !VEHICLE::GET_PED_IN_VEHICLE_SEAT(o.vehicle,-1).valid() &&
        !VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(o.vehicle);
}
void removeMembers(const std::vector<Owned>& members) {
    for (auto it=members.rbegin();it!=members.rend();++it)
        if (emptyOwned(*it)) deleteOwned(it->vehicle);
}
void stop(const char* why) {
    if (!work.members.empty()) removeMembers(work.members);
    cancel(); report("%s",why);
}

bool occupancyAvailable() {
    return nativeExists(0x8832864DA60C0E9Aull) && nativeExists(0x8F49AC9944BF22DDull);
}
int deleteOwned(Vehicle v) {
    if (!KEROSENE_API_HAS(api,delete_spawned) || !api->delete_spawned) return KEROSENE_NOT_ACTIVE;
    const uint64_t handle[]={v.a,v.b};
    return api->delete_spawned(api->context,handle);
}
// Only the explicit, confirmed menu action can reach the world-vehicle
// natives. A replacement always goes through the host's ownership check.
void deleteCurrent(Ped player,Vehicle v,uint64_t key,uintptr_t confirmedTicket) {
    if (busy() || ticket!=confirmedTicket || !player.valid() || playerPed()!=player ||
        seated(player)!=v || !key || model(v)!=key)
        return report("Vehicle changed. Deletion canceled.");
    if (!occupancyAvailable() || !nativeExists(0xC090DDB8AFB2AB20ull) ||
        !nativeExists(0x5ACC207E04945AEFull))
        return report("Vehicle exit or occupancy check unavailable.");
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1)!=player || VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v)!=0)
        return report("Sit in the driver seat without passengers.");
    if (!(ENTITY::GET_ENTITY_SPEED(v)<1.f)) return report("Stop the vehicle before deleting it.");
    work={};
    work.stage=Stage::ExitForDeletion;
    work.player=player;
    work.target=v;
    work.record.key=key;
    work.timeout=8;
    access::pending={};
    TASK::TASK_LEAVE_ANY_VEHICLE(player,0,0);
    report("Exiting before deletion. Saved vehicles stay in the garage.");
}
void deleteTick(Ped player,Vehicle current,double dt) {
    const auto v=work.target;
    if (player!=work.player || !car(v) || model(v)!=work.record.key ||
        (current.valid() && current!=v) || !(ENTITY::GET_ENTITY_SPEED(v)<1.f))
        return stop("Vehicle or player changed. Deletion canceled.");
    if ((work.timeout-=dt)<=0) return stop("Could not exit and delete safely. Vehicle kept.");
    const auto driver=VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1);
    if ((driver.valid() && driver!=player) || VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v)!=0)
        return stop("Vehicle occupied. Deletion canceled.");
    if (current==v || driver==player) {
        if (work.frames) return stop("Re-entered vehicle. Deletion canceled.");
        return;
    }
    // Let the exit animation settle. Recheck both handle words, model,
    // player and seats every frame, including before any retry.
    if (!work.frames) {work.frames=1; work.settle=0.2; return;}
    if ((work.settle-=dt)>0) return;
    const int result=deleteOwned(v);
    if (result==KEROSENE_BAD_HANDLE) {
        if (!nativeExists(0xF7D1A79123E63D77ull) || !nativeExists(0x73B58F071DF56F62ull))
            return stop("Vehicle deletion unavailable.");
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v,TRUE,TRUE);
        Entity ref=v;
        VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&ref));
        if (car(v) && model(v)==work.record.key && nativeExists(0x42E65B68B32C7387ull)) {
            ref=v;
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
        }
    }
    if (!exists(v)) {
        if (previous.vehicle==v) previous={};
        tracking::watch={};
        versions::refresh(nullptr);
        return stop("Current vehicle deleted. Garage unchanged.");
    }
    if ((result!=KEROSENE_BAD_HANDLE && result!=KEROSENE_ERROR) || ++work.cleanupAttempts>=5)
        return stop("Game kept the vehicle. Garage unchanged.");
    work.settle=0.1;
}

// Probe only for an explicit spawn. Prefer level ground on the player's
// floor and avoid placing a second vehicle through another parked car.
bool nearbySpot(const float pos[4],Vector3& spot) {
    const float x=-std::sin(pos[3]),y=std::cos(pos[3]);
    const float ahead=work.original.valid()?8.f:5.f;
    const bool ground=nativeExists(0x9CE61954D5D63565ull);
    auto level=[&](Vector3& point) {
        if (!ground) return true;
        alignas(16) float z[4]{},normal[4]{};
        auto probe=point;
        probe.z=1000.f;
        if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(probe,reinterpret_cast<Any>(z),reinterpret_cast<Any>(normal))) return true;
        if (!std::isfinite(z[0]) || z[0]>pos[2]+1.25f || z[0]<pos[2]-4.f) return false;
        point.z=z[0]+1.35f;
        return true;
    };
    if (!work.record.rig.empty()) {
        auto& t=work.record.rig.front();
        for (float side:{8.f,-8.f,14.f,-14.f}) {
            spot={pos[0]+y*side,pos[1]-x*side,pos[2]+0.35f,0};
            if (!level(spot)) continue;
            bool clear=true;
            for (int i=0;i<=8;++i) {
                auto point=spot;
                point.x+=(y*t.x+x*t.y)*i/8.f;
                point.y+=(-x*t.x+y*t.y)*i/8.f;
                if ((i==8 && (!level(point) || std::abs(point.z-spot.z)>1.25f)) || MISC::IS_POSITION_OCCUPIED(point,3.f,FALSE,TRUE,TRUE,TRUE,FALSE,Entity{},FALSE)) {clear=false; break;}
            }
            if (clear) return true;
        }
        return false;
    }
    const bool occupied=nativeExists(0xBC7CEFEA7DA35C12ull);
    const float offsets[][2]={{ahead,0},{0,6},{0,-6},{-8,0},{ahead,6},{ahead,-6},{-8,6},{-8,-6}};
    for (const auto& offset:offsets) {
        const float f=offset[0],r=offset[1];
        spot={pos[0]+x*f+y*r,pos[1]+y*f-x*r,pos[2]+0.35f,0};
        if (!level(spot)) continue;
        if (!occupied || !MISC::IS_POSITION_OCCUPIED(spot,3.f,FALSE,TRUE,TRUE,TRUE,FALSE,Entity{},FALSE)) return true;
    }
    return false;
}
void spawnJob(void* token) {
    // spawn_vehicle yields on Kerosene's job fiber. Do not retain a pointer
    // into Request across the call. Shutdown or Effects Off invalidates it.
    const auto generation=reinterpret_cast<uintptr_t>(token);
    if (!api || generation!=ticket || work.stage!=Stage::Queued) return;
    auto c=api->context;
    float pos[4]{};
    if (playerPed()!=work.player || api->get_player_position(c,pos)!=KEROSENE_OK)
        return stop("Player unavailable. Spawn canceled.");
    uint64_t handle[2]{};
    Vector3 spot{};
    Vehicle parent{};
    const auto index=work.members.size();
    if (index) {
        auto owned=work.members[index==1?0:1];
        parent=owned.vehicle;
        if (!car(parent) || model(parent)!=owned.key) return stop("Trailer setup changed.");
        auto& child=work.record;
        spot=ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(parent,{child.x,child.y,child.z,0});
        pos[3]=ENTITY::GET_ENTITY_HEADING(parent)+child.yaw;
    } else if (!nearbySpot(pos,spot)) return stop("No clear spawn position. Move to open space.");
    int rc=api->spawn_vehicle(c,work.record.key,spot.x,spot.y,spot.z,pos[3],handle);
    if (!api || generation!=ticket) return;
    if (rc==KEROSENE_LIMIT) return stop("Spawn limit reached. Clear unused vehicles first.");
    if (rc!=KEROSENE_OK || !(handle[0] || handle[1])) return stop("Spawn failed. Previous vehicle kept.");
    work.target=Vehicle{handle[0],handle[1]};
    if (index || !work.record.rig.empty()) {
        work.members.push_back({work.target,work.record.key});
        if (index) {
            auto& r=work.record;
            if (!emptyOwned(work.members.back()) || !emptyOwned(work.members[index==1?0:1]))
                return stop("Trailer setup unavailable.");
            if (index==1) VEHICLE::ATTACH_VEHICLE_TO_TRAILER(parent,work.target,2.f);
            else ENTITY::ATTACH_ENTITY_TO_ENTITY(work.target,parent,-1,{r.x,r.y,r.z,0},
                {r.pitch,r.roll,r.yaw,0},FALSE,FALSE,FALSE,FALSE,2);
        }
    }
    work.stage=Stage::Init;
    work.timeout=12;
}
void start(rr::Record r,Vehicle target={}) {
    if (busy()) return report("Restoration in progress.");
    if (r.gameBuild!=rr::build || api->game_build!=rr::build) return report("Incompatible vehicle build.");
    auto c=api->context;
    if (!r.key || (r.model!=rr::hex(r.key,16) && api->model_key(c,r.model.c_str())!=r.key))
        return report("Model key does not match the record.");
    if (KEROSENE_API_HAS(api,model_kind) && api->model_kind) {
        auto kind=api->model_kind(c,r.key);
        if (kind>=0 && kind!=KEROSENE_ENTITY_VEHICLE) return report("This model is not a vehicle.");
    }
    const bool applying=target.valid();
    if (!applying && !r.rig.empty()) {
        if (!hasTrailerQuery() || !occupancyAvailable() || !nativeExists(0x7423906E9A963923ull) ||
            !nativeExists(0x4F1ED7B7E7660CD7ull) || !nativeExists(0x91D0AAF83DCF226Aull) ||
            !nativeExists(0xBC7CEFEA7DA35C12ull) || (r.rig.size()>1 &&
            (!nativeExists(0x54F86920946442C7ull) || !nativeExists(0x6B68FAC1EAB5C3ADull))))
            return report("Trailer restoration unavailable.");
        for (auto& child:r.rig) {
            if (child.gameBuild!=rr::build || !child.key ||
                (child.model!=rr::hex(child.key,16) && api->model_key(c,child.model.c_str())!=child.key))
                return report("Invalid trailer or cargo model.");
            if (KEROSENE_API_HAS(api,model_kind) && api->model_kind) {
                int kind=api->model_kind(c,child.key);
                if (kind>=0 && kind!=KEROSENE_ENTITY_VEHICLE) return report("Invalid trailer or cargo type.");
            }
        }
    }
    if (!applying && (!KEROSENE_API_HAS(api,get_player_position) || !api->spawn_vehicle || !api->get_player_position || !api->post_job))
        return report("Spawning is unavailable on this Kerosene build.");
    auto p=playerPed();
    auto original=seated(p);
    if (!p.valid()) return report("Player unavailable.");
    if (applying && (original!=target || model(target)!=r.key)) return report("Select a matching vehicle.");
    work={};
    work.player=p;
    work.original=original;
    work.record=std::move(r);
    work.applying=applying;
    work.target=target;
    work.timeout=30;
    if (applying) { work.stage=Stage::Init; return; }
    work.stage=Stage::Queued;
    if (api->post_job(c,"Rare Rides vehicle",spawnJob,reinterpret_cast<void*>(++ticket))!=KEROSENE_OK)
        stop("Kerosene's job queue is busy. Try again.");
}
bool skip(uint32_t slot,uint32_t part) {
    return automatic && (slot==tracking::trackerSlot || tracking::isTracker(part));
}
void plan(const reader::Snapshot& live,bool loose) {
    work.changes.clear();
    work.cursor=0;
    if (loose) {
        for (auto part : work.record.loose)
            if (!skip(0,part) && !live.has(part)) work.changes.emplace_back(0,part);
    } else if (work.record.slots) {
        for (auto [slot,part] : *work.record.slots) {
            if (skip(slot,part)) continue;
            auto fitted=live.value(slot);
            if (part && part!=fitted) work.changes.emplace_back(0,part);
            else if (!part && fitted) work.changes.emplace_back(fitted,0);
        }
    }
}
bool batch() {
    auto v=work.target;
    const auto end=std::min(work.cursor+12,work.changes.size());
    const auto until=std::chrono::steady_clock::now()+std::chrono::microseconds(1500);
    while (work.cursor<end) {
        auto [off,on]=work.changes[work.cursor++];
        if (off) reader::remove(v,off);
        if (on && !reader::excluded(on) && !reader::skipSlot(reader::partSlot(on))) reader::add(v,on);
        if (std::chrono::steady_clock::now()>=until) break;
    }
    return work.cursor==work.changes.size();
}
void verify(const reader::Snapshot& live) {
    work.kitFailed=work.record.kit && live.kit!=work.record.kit;
    work.missedSlots=0; work.missedParts=0;
    if (work.record.slots) for (auto [slot,part] : *work.record.slots) {
        if (skip(slot,part)) continue;
        if (!live.slots.count(slot) || live.value(slot)!=part) ++work.missedSlots;
    }
    for (auto part : work.record.loose) if (!skip(0,part) && !live.has(part)) ++work.missedParts;
}
bool partial() { return work.presetFailed || work.kitFailed || work.missedSlots || work.missedParts; }
// Called only after confirming the new driver seat. A cosmetic mismatch
// does not invalidate a successful spawn. Never fall back to world deletion.
const char* replacePrevious() {
    const auto old=previous.vehicle;
    if (!replace || !old.valid() || old==work.target || !car(old)) return "";
    if (!previous.key || model(old)!=previous.key) return " Previous changed, kept.";
    if (!occupancyAvailable()) return " Previous kept (seat check unavailable).";
    const auto driver=VEHICLE::GET_PED_IN_VEHICLE_SEAT(old,-1);
    if (VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(old)!=0 || (driver.valid() && driver!=work.player))
        return " Previous occupied, kept.";
    // The old driver seat may briefly still reference the player.
    if (!driver.valid() && !previousMembers.empty()) {
        for (auto o:previousMembers) if (car(o.vehicle) && !emptyOwned(o)) return " Previous rig occupied or changed, kept.";
        removeMembers(previousMembers);
        previousMembers.clear();
    }
    const int result=driver.valid()?KEROSENE_ERROR:deleteOwned(old);
    if (result==KEROSENE_OK) return " Previous removed.";
    if (result==KEROSENE_ERROR && ++work.cleanupAttempts<5) {
        work.settle=0.1;
        return nullptr;
    }
    if (driver.valid()) return " Previous occupied, kept.";
    if (result==KEROSENE_BAD_HANDLE) return " Previous kept (ownership unconfirmed).";
    return " Previous kept (delete failed).";
}
void finish() {
    const char* outcome="";
    if (!work.applying) {
        outcome=replacePrevious();
        if (!outcome) return;
        previous={work.target,work.record.key};
        previousMembers.clear();
        if (!work.members.empty()) previousMembers.assign(work.members.begin()+1,work.members.end());
    }
    tracking::watch={};
    versions::refresh(nullptr);
    if (!work.members.empty()) report("%s restored%s.%s",loadLabel(work.record).c_str(),
        work.rigPartial || !work.record.complete?" (partial parts)":"",outcome);
    else if (partial()) report("Partial restore: %d slots, %d loose parts unverified%s%s.%s",work.missedSlots,work.missedParts,
        work.kitFailed?", kit":"",work.presetFailed?", preset":"",outcome);
    else report("%s. Saved parts checked%s.%s",work.applying?"Build applied":"Driver seat confirmed",
        work.record.complete?"":" (partial source)",outcome);
    cancel();
}
void tick(Ped p,Vehicle current,double dt) {
    if (!busy()) return;
    if (work.stage==Stage::ExitForDeletion) return deleteTick(p,current,dt);
    if ((work.timeout-=dt)<=0) return stop("Vehicle request timed out. Previous car kept.");
    if (work.stage==Stage::Queued) return;
    auto v=work.target;
    const auto& r=work.record;
    if (p!=work.player || !car(v) || ENTITY::IS_ENTITY_DEAD(v) || model(v)!=r.key ||
        (work.applying && current!=v) || (!work.applying && current.valid() && current!=work.original && current!=v))
        return stop("Vehicle or player changed. Restoration canceled.");
    if (work.frames>0) {--work.frames;return;}
    if (work.settle>0 && (work.settle-=dt)>0) return;
    switch(work.stage) {
    case Stage::Init: {
        if (++work.retries<4) return;
        const auto kit=reader::kit(v);
        if (r.kit && !kit && work.retries<18) return;
        if (!work.applying) VEHICLE::SET_VEHICLE_FIXED(v);
        auto preset=r.preset;
        if (!preset && r.kit && kit && kit!=r.kit) {
            auto m=reader::match(r.key,r.kit);
            if (m) preset=m->firstPreset;
        }
        if (preset) {
            if (reader::safePreset(preset) && nativeExists(reader::apply)) {
                vh::invoke<void>(reader::apply,v,uint64_t(preset));
                reader::remember(v,r.key,preset);
                work.frames=5;
            } else work.presetFailed=true;
        } else reader::remember(v,r.key,0);
        work.stage=Stage::Kit;
        return;
    }
    case Stage::Kit: {
        auto live=reader::snapshot(v);
        if (live.fitted.empty() && work.retries++<30) return;
        plan(live,false);
        work.stage=Stage::Slots;
        return;
    }
    case Stage::Slots:
        if (!batch()) return;
        work.frames=2;
        work.stage=work.revisited?Stage::Verify:Stage::Loose;
        if (work.revisited) work.settle=0.4;
        work.changes.clear();
        work.cursor=0;
        return;
    case Stage::Loose:
        if (!work.cursor) plan(reader::snapshot(v),true);
        if (!batch()) return;
        work.settle=0.4;
        work.stage=Stage::Verify;
        return;
    case Stage::Verify: {
        auto live=reader::snapshot(v);
        verify(live);
        // Loose items (and some preset dependencies) can displace a slot.
        // Explicit slot state wins. Make one bounded repair pass, then report.
        if (work.missedSlots && !work.revisited) {
            work.revisited=true;
            plan(live,false);
            if (!work.changes.empty()) {
                work.stage=Stage::Slots;
                return;
            }
        }
        if (work.applying) return finish();
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(v,0.f);
        if (!work.members.empty()) {
            work.rigPartial |= partial();
            const auto n=work.members.size();
            if (n==1) work.root=std::move(work.record);
            if (n>=2 && trailerOf(work.members[0].vehicle)!=work.members[1].vehicle)
                return stop("Could not hitch trailer. Try level ground.");
            for (size_t i=2;i<n;++i)
                if (!ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(work.members[i].vehicle,work.members[1].vehicle))
                    return stop("Could not secure cargo.");
            if (n<=work.root.rig.size()) {
                work.record=work.root.rig[n-1];
                work.stage=Stage::Queued;
                work.timeout=30;
                work.retries=work.missedParts=work.missedSlots=0;
                work.revisited=work.kitFailed=work.presetFailed=false;
                if (api->post_job(api->context,"Rare Rides trailer",spawnJob,reinterpret_cast<void*>(++ticket))!=KEROSENE_OK)
                    stop("Trailer spawn queue busy.");
                return;
            }
            work.record=std::move(work.root);
            work.target=work.members.front().vehicle;
        }
        work.stage=Stage::Seat;
        work.timeout=3;
        return;
    }
    case Stage::Seat: {
        auto driver=VEHICLE::GET_PED_IN_VEHICLE_SEAT(v,-1);
        if (current==v && driver==p) return finish();
        if (work.cleanupAttempts) return stop("Driver seat changed. Previous vehicle kept.");
        if (driver.valid() && driver!=p) return stop("Driver seat occupied. Previous car kept.");
        if (!driver.valid() && !work.seatRequested) {
            work.seatRequested=true;
            PED::SET_PED_INTO_VEHICLE(p,v,-1);
        }
        return;
    }
    default: return;
    }
}
} // namespace motor
