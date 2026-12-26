#pragma once
// This is the only bridge to the checkout's build-checked vehmods.cpp.
// No game pointer survives a call into the adapter. Called on script fibers only.
namespace reader {
struct Functions {
    decltype(&getVehicleParts) list{};
    decltype(&addVehiclePart) add{};
    decltype(&removeVehiclePart) remove{};
    decltype(&vehicleModFits) fits{};
} sdk;
void bind() {
#ifdef RR_SIMULATION
    sdk = {getVehicleParts, addVehiclePart, removeVehiclePart, vehicleModFits};
#else
    const auto hook = GetModuleHandleW(L"ViceHook.dll");
    auto resolve = [hook](auto& fn, const char* name) {
        auto proc = hook ? GetProcAddress(hook, name) : nullptr;
        static_assert(sizeof(fn) == sizeof(proc));
        memcpy(&fn, &proc, sizeof(fn));
    };
    resolve(sdk.list, "getVehicleParts");
    resolve(sdk.add, "addVehiclePart");
    resolve(sdk.remove, "removeVehiclePart");
    resolve(sdk.fits, "vehicleModFits");
#endif
}
uint32_t kit(Vehicle v) {
    vmods::Info info{};
    return vmods::inspect(v, &info) ? vmods::kit(info) : 0;
}
bool listed(Vehicle v, uint32_t* out, int& n) {
    n = sdk.list ? sdk.list(v, out, 1024) : -1;
    return n > 0 && n <= 1024;
}
bool fallback(Vehicle v, uint32_t* out, int& n, uint32_t slot, uint32_t& fitted) {
    vmods::Info info{};
    n = 0;
    if (!vmods::inspect(v, &info)) return false;
    std::vector<vmods::Part> parts;
    if (vmods::parts(info, &parts) && parts.size() <= 1024)
        for (const auto& part : parts) out[n++] = part.hash;
    return vmods::slot(info, slot, &fitted);
}
bool remove(Vehicle v, uint32_t part) {
    if (sdk.remove && sdk.remove(v, part)) return true;
    constexpr uint64_t native = 0xBAF45734DD937C4Eull;
    if (!nativeExists(native)) return false;
    vh::invoke<void>(native, v, uint64_t(part));
    return true;
}
bool add(Vehicle v, uint32_t part) {
    if (sdk.fits && sdk.fits(v, part) == 0) return false;
    if (sdk.add && sdk.add(v, part)) return true;
    constexpr uint64_t native = 0xF8D9720AB9633C40ull;
    if (!nativeExists(native)) return false;
    vh::invoke<void>(native, v, uint64_t(part), uint64_t(0));
    return true;
}

constexpr uint64_t possible = 0xC16C62D9131B10A7ull, apply = 0x6641A3E95C5A9BCFull;
bool safePreset(uint32_t hash) {
    return hash && hash != 0x526BC3A0 && hash != 0x6459677B && hash != 0x691E2C3B;
}
struct Applied { Vehicle v; uint64_t key; uint32_t preset; };
std::array<Applied,64> history{};
size_t next{};
void remember(Vehicle v, uint64_t key, uint32_t preset) {
    for (auto& old : history) if (old.v == v) old = {};
    if (preset) history[next++ % history.size()] = {v, key, preset};
}
uint32_t knownPreset(Vehicle v, uint64_t key) {
    for (const auto& old : history) if (old.v == v && old.key == key) return old.preset;
    return 0;
}

// Same managed array layout as Kerosene vehpresets.cpp. Copy immediately,
// without retaining any game pointers across menu callbacks.
std::vector<uint32_t> query(Vehicle v) {
    if (!nativeExists(possible)) return {};
    alignas(16) uint64_t out[8]{};
    vh::invoke<void>(possible, v, reinterpret_cast<Any>(out));
    auto addr = out[0];
    if (addr < 65536 || addr > UINTPTR_MAX - 0x1028) return {};
    uint64_t count{};
    if (!ReadProcessMemory(GetCurrentProcess(), (void*)(addr+0x10), &count, sizeof count, nullptr)
        || !count || count > 1024) return {};
    std::vector<uint32_t> list(size_t(count), 0);
    if (!ReadProcessMemory(GetCurrentProcess(), (void*)(addr+0x28), list.data(), list.size()*4, nullptr)) return {};
    return list;
}
} // reader
