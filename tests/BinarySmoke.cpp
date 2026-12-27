#include <windows.h>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>
#include "../garage/Garage.h"
#include "../vendor/Kerosene/include/kerosene_addon.h"

namespace {
KeroTickFn tick;
unsigned pages,items;
bool indexed;
std::set<std::string> persisted;
std::string labels[512];
DWORD mainThread;
unsigned row(const char* name) {
    assert(mainThread==GetCurrentThreadId() && items<511);
    labels[++items]=name;
    return items;
}
template<class Fn> Fn get(HMODULE dll,const char* name) {
    auto addr=GetProcAddress(dll,name);
    assert(addr);
    Fn fn;
    memcpy(&fn,&addr,sizeof(fn));
    return fn;
}
}
int main() {
    namespace fs=std::filesystem;
    mainThread=GetCurrentThreadId();
    const auto base=fs::canonical("build");
    auto data=base/rr::wide("rr-binary-"+rr::guid());
    assert(fs::create_directory(data));
    // Scope the change to this process. Fail before loading if the override
    // cannot be installed. Only the inert DLL beside the test EXE is used.
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA",data.c_str()));
    const auto path=base/"RareRides.asi";
    auto lib=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    assert(lib && GetProcAddress(lib,"kerosene_addon_manifest"));
    auto init=get<KeroseneAddonInitFn>(lib,"kerosene_addon_init");
    auto stop=get<KeroseneAddonShutdownFn>(lib,"kerosene_addon_shutdown");
    auto query=get<KeroseneAddonInfoFn>(lib,"kerosene_addon_info");
    KeroseneAddonInfoV1 info{};
    info.size=sizeof(info);
    assert(!query(&info) && info.abi_minor==2 && !strcmp(info.id,"local.rare-rides") && !strcmp(info.version,"2.3.0"));
    KeroseneApiV1 a{};
    a.size=offsetof(KeroseneApiV1,get_workshop_info);
    a.abi_major=1; a.abi_minor=2;
    a.menu_create=[](void*,const char*) {return ++pages;};
    a.menu_clear=[](void*,KeroMenu){return 0;};
    a.register_tick=[](void*,KeroTickFn fn,void*){tick=fn;return 0;};
    a.add_link=[](void*,KeroMenu,const char* name,const char*,KeroMenu){return row(name);};
    a.add_header=[](void*,KeroMenu,const char* name){return row(name);};
    a.add_toggle=[](void*,KeroMenu,const char* name,const char*,int32_t,KeroToggleFn,void*){return row(name);};
    a.add_action=[](void*,KeroMenu,const char* name,const char*,KeroActionFn,void*) {
        if (std::string(name)=="Favorites  >") indexed=true;
        return row(name);
    };
    a.add_int=[](void*,KeroMenu,const char* name,const char*,int32_t,int32_t,int32_t,int32_t,const char*,KeroIntFn,void*){return row(name);};
    a.add_text_input=[](void*,KeroMenu,const char* name,const char*,const char*,const char*,KeroStringFn,void*){return row(name);};
    a.add_list=[](void*,KeroMenu,const char* name,const char*,const char* const*,uint32_t,int32_t,KeroIntFn,void*){return row(name);};
    a.add_info=[](void*,KeroMenu,const char* name,const char*,KeroTextFn,void*) {return row(name);};
    a.item_set_toggle=[](void*,KeroItem,int32_t){return 0;};
    a.item_set_saved=[](void*,KeroItem item,int32_t){persisted.insert(labels[item]); return 0;};
    a.subscribe=[](void*,uint32_t,KeroEventFn,void*){return 1;};
    a.get_state=[](void*){return 0u;};
    a.model_key=[](void*,const char*)->uint64_t{return 1;};
    assert(init(&a)==KEROSENE_ERROR && fs::is_empty(data));
    a.game_build=rr::build;
    auto garage=data/"RareRides"/"Garage";
    auto seed=garage/"Favorites"/"BRG Comet '88 Widebody.rrcar";
    for (int run=0;run<2;++run) {
        pages=items=0; indexed=false;
        assert(init(&a)==0 && tick && pages==4);
        for(int i=0; !indexed && i<3000; ++i) {tick(nullptr,0.02); Sleep(1);}
        assert(indexed && fs::exists(seed)==(run==0));
        assert(persisted.size()==4 && persisted.count("Save Trailer and Cargo") && persisted.count("Steal Unstealable Cars") &&
            persisted.count("Remove Trackers on Entry") && persisted.count("Replace Previous Spawn"));
        unsigned old=items;
        for (int i=0;i<10000;++i) tick(nullptr,0.016);
        assert(items==old);
        stop();
        if (!run) assert(fs::remove(seed));
    }
    assert(FreeLibrary(lib));
    assert(fs::canonical(data).parent_path()==base && data.filename().u8string().find("rr-binary-")==0);
    fs::remove_all(data);
    std::cout<<"PASS compiled ASI: exports, ABI 1.2, optional calls absent, saved keys, restart, no reseed and idle menu.\n";
}
