#pragma once
// Kerosene ABI 1.2 has static links but no push/pop or link callback.
// Folder, search, picker and action views share one menu. No row retains a
// pointer into a previous result or into the worker's metadata index.
namespace garage {
using namespace rr;
using Action=std::function<void()>;
using Finish=std::function<void(Reply&&)>;
enum class View { Browser, Vehicle, Directory, Destination, Save, Confirm };
struct Session {
    KeroMenu menu{},options{};
    Page page, picker;
    Entry selected;
    Folder folder;
    Record captured;
    bool manage{},copy{},movingFolder{},redraw{},initialized{};
    View view=View::Browser, cancelTo=View::Browser;
    string question;
    Action confirmed;
    Finish pending;
    std::unique_ptr<Worker> worker;
};
Session ui;
fs::path testHome;
uintptr_t serial=0;
struct Callback {
    uintptr_t token;
    std::function<void(int,const char*)> invoke;
};
std::vector<Callback> callbacks;
void* bindRow(std::function<void(int,const char*)> fn) {
    callbacks.push_back({++serial,std::move(fn)});
    return reinterpret_cast<void*>(serial);
}
void dispatch(void* data,int n=0,const char* text=nullptr) {
    if (ui.pending) {ui.redraw=true; return report("Garage busy. Please wait.");}
    for (auto& row : callbacks) if (row.token==reinterpret_cast<uintptr_t>(data)) {
        auto fn=row.invoke;
        try { fn(n,text); }
        catch(const std::exception& ex) { ui.redraw=true; report("%s",ex.what()); }
        return;
    }
}
void press(void* data) { dispatch(data); }
void change(void* data,int32_t n) { dispatch(data,n); }
void type(void* data,const char* value) { dispatch(data,0,value); }
void show(View v) {
    ui.view=v;
    ui.redraw=true;
    if (v!=View::Confirm) ui.confirmed=nullptr;
}
void back() { show(View::Browser); }
void confirm(string question,Action fn) {
    ui.cancelTo=ui.view;
    ui.question=std::move(question);
    ui.confirmed=std::move(fn);
    show(View::Confirm);
}
void request(Task task, Finish finish) {
    if (!ui.worker || ui.pending) return report("Garage unavailable or busy.");
    ui.pending=std::move(finish);
    if (!ui.worker->submit(std::move(task))) {
        ui.pending=nullptr;
        report("Garage worker unavailable. Try again.");
    }
}
void receive(Page p) {
    ui.page=std::move(p);
    ui.initialized=true;
    back();
}
void refresh() {
    if (!ui.worker) return;
    request(ui.worker->refresh(ui.page.query),[](Reply&& r) {
        const bool first=!ui.initialized;
        receive(std::move(r.page));
        if (ui.page.skipped) report("Garage skipped %zu unreadable files, links or folders.",ui.page.skipped);
        else if (!first) report("Garage refreshed.");
    });
}
void navigate(Query q) {
    request([q](Store& db){ Reply r; r.page=db.browse(q); return r; },[](Reply&& r) {
        if (r.page.query.destinations) {
            ui.picker=std::move(r.page);
            show(View::Destination);
        } else receive(std::move(r.page));
    });
}
void edit(std::function<void(Store&)> work,string message) {
    const auto q=ui.page.query;
    request([q,work=std::move(work)](Store& db) {
        work(db);
        Reply r; r.page=db.browse(q);
        return r;
    },[message](Reply&& r) { receive(std::move(r.page)); report("%s",message.c_str()); });
}
void loadVehicle(bool apply) {
    if (motor::busy()) return report("Wait for the current vehicle request.");
    const auto e=ui.selected;
    Vehicle target=apply?seated(playerPed()):Vehicle{};
    if (apply && (!target.valid() || model(target)!=e.key)) return report("Sit in a matching vehicle first.");
    auto token=motor::ticket;
    request([e](Store& db) {
        Reply r; r.vehicle=db.load(e); return r;
    },[apply,target,token](Reply&& r) {
        if (token!=motor::ticket) return;
        if (apply) show(View::Vehicle);
        motor::start(std::move(*r.vehicle),target);
    });
}
// The callback is on the UI fiber. Only the worker touches the garage index.
void KEROSENE_CALL quickSave(void*, KeroHotkey, uint32_t event) {
    if (event != KEROSENE_HOTKEY_DOWN) return;
    if (!ui.initialized || ui.pending || motor::busy()) return report("Garage busy. Try saving again.");
    try {
        auto record=motor::capture();
        const auto query=ui.page.query;
        request([record,query](Store& db) mutable {
            const auto base=record.name;
            for (unsigned n=2; db.collision("",record.name); ++n)
                record.name=base+" ("+std::to_string(n)+")";
            db.save("",record);
            Reply reply;
            reply.page=db.browse(query);
            reply.vehicle=std::move(record);
            return reply;
        },[](Reply&& reply) {
            receive(std::move(reply.page));
            report("Saved to Garage root: %s - %s%s",reply.vehicle->name.c_str(),motor::loadLabel(*reply.vehicle).c_str(),
                   reply.vehicle->complete?"":" (partial capture)");
        });
    } catch (const std::exception& ex) { report("%s",ex.what()); }
}
void registerQuickSave() {
    if (!KEROSENE_API_HAS(api,register_hotkey) || !api->register_hotkey) return;
    KeroHotkeyDescV1 desc{};
    desc.size=sizeof(desc);
    desc.id="save-root";
    desc.name="Save Car to Garage Root";
    desc.description="Save a new copy of the occupied vehicle. Duplicate names are numbered.";
    desc.pad=KEROSENE_PAD_R3 | KEROSENE_PAD_LEFT;
    desc.flags=KEROSENE_HOTKEY_IN_VEHICLE | KEROSENE_HOTKEY_KEEP_FROM_GAME;
    desc.callback=quickSave;
    auto hotkey=api->register_hotkey(api->context,&desc);
    if (!hotkey) return report("Garage hotkey unavailable. Check Kerosene hotkey limits.");
    if (KEROSENE_API_HAS(api,add_hotkey_row) && api->add_hotkey_row)
        api->add_hotkey_row(api->context,ui.options,hotkey);
}
void saveAs() {
    if (motor::busy()) return report("Wait until restoration finishes.");
    ui.captured=motor::capture();
    show(View::Save);
}
void deleteCurrent() {
    if (motor::busy()) return report("Wait for the current vehicle request.");
    const auto p=playerPed();
    const auto v=seated(p);
    if (!v.valid()) return report("Sit in the vehicle you want to delete.");
    const auto key=model(v);
    if (!key) return report("Cannot identify the vehicle.");
    const auto m=reader::match(key);
    const string label=m?m->display:hex(key,16);
    const auto ticket=motor::ticket;
    confirm("Remove "+label+" from the world? Garage unchanged.",[p,v,key,ticket] {
        motor::deleteCurrent(p,v,key,ticket);
    });
}
void saveNew() {
    auto r=ui.captured;
    auto dir=ui.page.query.dir;
    request([r,dir](Store& db) {
        Reply reply;
        reply.collision=db.collision(dir,r.name);
        return reply;
    },[r,dir](Reply&& reply) {
        auto existing=reply.collision;
        Action commit=[r,dir,existing] {
            edit([=](Store& db){ db.save(dir,r,existing?&*existing:nullptr); },"Vehicle saved.");
        };
        if (existing && !r.complete) return report("Partial capture. Choose a different name.");
        if (existing) confirm("Replace "+existing->name+" ("+motor::loadLabel(r)+")?",commit);
        else if (!r.complete) confirm("Save partial capture? Missing kit or slots.",commit);
        else commit();
    });
}
void update() {
    if (motor::busy()) return report("Wait until restoration finishes.");
    auto r=motor::capture();
    if (!r.complete) return report("Incomplete capture. Use Save As with a new name.");
    auto e=ui.selected;
    confirm("Replace "+e.name+" with "+r.display+" ("+motor::loadLabel(r)+")?",[e,r] {
        edit([e,r](Store& db){ db.save(e.folder,r,&e); },"Saved build updated.");
    });
}
void choose(bool folder,bool copy) {
    ui.movingFolder=folder;
    ui.copy=copy;
    Query q; q.destinations=true;
    navigate(q);
}
void to(const string& dir) {
    auto e=ui.selected; auto f=ui.folder;
    if (ui.movingFolder) edit([f,dir](Store& db){db.moveFolder(f,dir,leaf(f.path));},"Folder moved.");
    else {
        bool copy=ui.copy;
        edit([e,dir,copy](Store& db){db.transfer(e,dir,copy);},copy?"Vehicle copied.":"Vehicle moved.");
    }
}
string location(const string& dir) { return dir.empty()?"Garage":dir; }
bool failed;
void check(KeroItem item) { if (!item) failed=true; }
void header(const string& name) { check(api->add_header(api->context,ui.menu,name.c_str())); }
void button(const string& label,const string& hint,Action fn) {
    check(api->add_action(api->context,ui.menu,label.c_str(),hint.c_str(),press,
        bindRow([fn=std::move(fn)](int,const char*){fn();})));
}
void input(const char* label,const string& hint,const string& value,std::function<void(string)> fn) {
    check(api->add_text_input(api->context,ui.menu,label,hint.c_str(),label,value.c_str(),type,
        bindRow([fn=std::move(fn)](int,const char* s){fn(s?s:"");})));
}
void list(const char* name,const char* const* options,unsigned count,int selected,std::function<void(int)> fn) {
    check(api->add_list(api->context,ui.menu,name,"Use left and right.",options,count,selected,change,
        bindRow([fn=std::move(fn)](int n,const char*){fn(n);})));
}
void pagination(const Page& p) {
    if (p.pages<=1) return;
    auto q=p.query;
    const auto pages=std::min(p.pages,size_t(INT_MAX));
    auto fmt="%d / "+std::to_string(pages);
    check(api->add_int(api->context,ui.menu,"Page","Use left and right.",int(q.page+1),1,int(pages),1,fmt.c_str(),
        change,bindRow([q](int n,const char*) mutable {q.page=size_t(n-1); navigate(q);})));
}
void vehicleView() {
    auto e=ui.selected;
    header(e.name);
    button("Back to Garage",location(e.folder),back);
    button("Spawn","Restore this vehicle, saved trailer and cargo, then enter the driver seat.",[]{loadVehicle(false);});
    button("Apply to Current Vehicle","Apply only the lead vehicle customization to the same model.",[e] {
        auto v=seated(playerPed());
        if (!v.valid() || model(v)!=e.key) return report("Sit in a matching vehicle first.");
        confirm("Replace current customization with "+e.name+"?",[v]{
            if (seated(playerPed())!=v) { show(View::Vehicle); return report("Vehicle changed. Apply canceled."); }
            loadVehicle(true);
        });
    });
    button("Update Saved Vehicle","Replace this build with your current vehicle. Keeps its ID and name.",update);
    button("Save As","Capture the occupied vehicle under a new name in the browsed folder.",saveAs);
    button(e.starred()?"Remove from Favorites":"Add to Favorites",
        e.folder=="Favorites"?"Move this original to the garage root.":"Changes the favorite flag on this build.",[e] {
            edit([e](Store& db){db.toggleFavorite(e);},"Favorites updated.");
        });
    input("Rename","Change this vehicle's name.",e.name,[e](string name) {
        edit([e,name](Store& db){db.rename(e,name);},"Vehicle renamed.");
    });
    button("Move To  >","Keep this record's identity.",[]{choose(false,false);});
    button("Copy To  >","Create a separate build.",[]{choose(false,true);});
    button("Delete","Move the original build to Recycle.",[e] {
        confirm("Recycle "+e.name+" in "+location(e.folder)+"?",[e] {
            edit([e](Store& db){db.recycle(e);},"Vehicle moved to Recycle.");
        });
    });
    header(e.display+"  |  "+std::to_string(e.partCount)+" parts");
}
void folderView() {
    auto f=ui.folder;
    header(leaf(f.path));
    button("Back to Garage","Cancel.",back);
    button("Open","Browse this folder.",[f]{auto q=ui.page.query; q.dir=f.path; q.page=0; navigate(q);});
    input("Rename","Rename this folder.",leaf(f.path),[f](string name) {
        edit([f,name](Store& db){db.moveFolder(f,parent(f.path),name);},"Folder renamed.");
    });
    button("Move To  >","Move the entire folder.",[]{choose(true,false);});
    button("Delete","Move this folder and all its vehicles to Recycle.",[f] {
        confirm("Recycle "+std::to_string(f.vehicles)+" vehicles and folder "+leaf(f.path)+"?",[f] {
            edit([f](Store& db){db.recycleFolder(f);},"Folder moved to Recycle.");
        });
    });
}
void browser() {
    const auto& p=ui.page;
    auto q=p.query;
    if (!ui.initialized) {
        header(ui.pending?"Indexing garage...":"Garage unavailable");
        if (!ui.pending && ui.worker) button("Refresh","Retry opening the garage.",refresh);
        return;
    }
    if (!q.dir.empty()) {
        header(q.dir);
        button("Parent Folder",location(parent(q.dir)),[q]() mutable {q.dir=parent(q.dir); q.page=0; navigate(q);});
    }
    button("Save Current Vehicle","Capture now and name the build in "+location(q.dir)+".",saveAs);
    button("Delete Current Vehicle","Exit and remove the stopped vehicle you drive. No passengers. Garage files stay intact.",deleteCurrent);
    input("Search","Find part of a name or model. Enter blank text to clear.",q.text,[q](string text) mutable {
        q.text=text; q.page=0; navigate(q);
    });
    if (!q.text.empty()) {
        static const char* scopes[]={"Entire Garage","This Folder","Include Subfolders"};
        list("Search In",scopes,3,int(q.scope),[q](int n) mutable {q.scope=Scope(n); q.page=0; navigate(q);});
        button("Clear Search","Return to the folder.",[q]() mutable {q.text.clear(); q.page=0; navigate(q);});
    }
    if (depth(q.dir)<2 && q.text.empty())
        input("Create Folder","Make a folder here.","",[q](string name) {
            edit([q,name](Store& db){db.createFolder(q.dir,name);},"Folder created.");
        });
    check(api->add_toggle(api->context,ui.menu,"Manage Mode","Select a vehicle or folder to manage it.",ui.manage,change,
        bindRow([](int n,const char*) {ui.manage=n!=0; back();})));
    static const char* sort[]={"A-Z","Recently Added","Recently Modified","Model"};
    list("Sort By",sort,4,int(q.sort),[q](int n) mutable {q.sort=Sort(n); q.page=0; navigate(q);});
    if (!p.folders.empty()) header("");
    for (const auto& f : p.folders) {
        const bool manage=ui.manage && f.path!="Favorites";
        button(leaf(f.path)+"  >",manage?"Open, rename, move or recycle.":"Browse "+f.path,[f,manage,q]() mutable {
            if (manage) {ui.folder=f; show(View::Directory);}
            else {q.dir=f.path; q.page=0; navigate(q);}
        });
    }
    if (!p.vehicles.empty()) header("");
    for (const auto& e : p.vehicles) {
        auto hint=e.display+" ("+e.model+") | "+std::to_string(e.partCount)+" parts | "+location(e.folder);
        if (!e.complete) hint+=" | Partial slot data";
        if (e.starred()) hint+=" | Favorite";
        button(e.name+(ui.manage?"  >":""),hint,[e] {
            ui.selected=e;
            if (ui.manage) show(View::Vehicle); else loadVehicle(false);
        });
    }
    pagination(p);
    header(std::to_string(p.total)+" vehicles");
    check(api->add_link(api->context,ui.menu,"Garage Options","Change trailer saving, spawn replacement or refresh files.",ui.options));
}
void render() {
    failed=false;
    ui.redraw=false;
    callbacks.clear();
    api->menu_clear(api->context,ui.menu);
    switch (ui.view) {
    case View::Browser: browser(); break;
    case View::Vehicle: vehicleView(); break;
    case View::Directory: folderView(); break;
    case View::Destination:
        header(ui.copy?"Copy to":"Move to");
        button("Cancel","Keep the original location.",[]{show(ui.movingFolder?View::Directory:View::Vehicle);});
        for (const auto& f : ui.picker.folders) {
            if (ui.movingFolder && (depth(f.path)>=2 || f.path==ui.folder.path || under(ui.folder.path,f.path))) continue;
            button(location(f.path),"Select this destination.",[f]{to(f.path);});
        }
        pagination(ui.picker);
        break;
    case View::Save:
        header(ui.captured.display+"  |  "+std::to_string(ui.captured.count())+" parts");
        header(motor::loadLabel(ui.captured));
        if (!ui.captured.complete) header("Partial capture - some slots unknown");
        input("Vehicle Name","Edit the suggested name.",ui.captured.name,[](string name){
            validateName(name); ui.captured.name=name;
        });
        button("Save","Save to "+location(ui.page.query.dir),saveNew);
        button("Cancel","Discard this capture.",back);
        break;
    case View::Confirm:
        header(ui.question);
        button("Cancel","Keep the original.",[]{show(ui.cancelTo);});
        button("Confirm",ui.question,[]{auto fn=ui.confirmed; show(ui.cancelTo); if (fn) fn();});
        break;
    }
    if (failed) report("Kerosene page limit reached. Check addon limits.");
}
void tick() {
    if (!ui.menu) return;
    if (ui.pending) {
        Reply reply;
        if (ui.worker->take(reply)) {
            auto finish=std::move(ui.pending);
            ui.pending=nullptr;
            if (!reply.error.empty()) {
                report("%s",reply.error.c_str());
                ui.redraw=true;
            } else finish(std::move(reply));
        }
    }
    if (ui.view==View::Confirm && !(api->get_state(api->context)&KEROSENE_STATE_MENU_OPEN))
        show(ui.cancelTo);
    if (ui.redraw) render();
}
void init(KeroMenu mainPage) {
    auto c=api->context;
    if (!api->add_text_input || !api->add_int || !api->add_list) {
        api->add_header(c,mainPage,"Garage unavailable on this API");
        return;
    }
    ui.menu=api->menu_create(c,"Garage Manager");
    ui.options=api->menu_create(c,"Garage Options");
    if (!ui.menu || !ui.options || !api->add_link(c,mainPage,"Garage Manager","Browse and manage saved builds.",ui.menu)) {
        ui.menu=0;
        return report("Garage page unavailable.");
    }
    auto toggle=api->add_toggle(c,ui.options,"Replace Previous Spawn","Remove the last empty Rare Rides spawn after driver entry, even if some parts did not restore.",
        1,[](void*,int32_t n){motor::replace=n!=0;},nullptr);
    if (toggle && api->item_set_saved) api->item_set_saved(c,toggle,1);
    toggle=api->add_toggle(c,ui.options,"Save Trailer and Cargo","Include the attached trailer and vehicles on it in new saves and updates. Off saves only your vehicle.",
        0,[](void*,int32_t n){motor::saveRig=n!=0;},nullptr);
    if (toggle && api->item_set_saved) api->item_set_saved(c,toggle,1);
    api->add_action(c,ui.options,"Refresh Garage","Rebuild the index after Explorer changes.",[](void*) {
        if (!ui.pending) refresh();
    },nullptr);
    try {
#ifdef RR_SIMULATION
        require(!testHome.empty(),"No isolated test directory.");
        auto home=testHome;
#else
        wchar_t local[32768];
        const auto len=GetEnvironmentVariableW(L"LOCALAPPDATA",local,DWORD(std::size(local)));
        require(len && len<std::size(local) && fs::path(local).is_absolute(),"Local app data is unavailable.");
        auto home=fs::path(local)/L"RareRides";
#endif
        ui.worker=std::make_unique<Worker>(home);
        registerQuickSave();
        refresh();
    } catch(const std::exception& ex) { ui.redraw=true; report("%s",ex.what()); }
    render();
}
void shutdown() {
    motor::reset();
    callbacks.clear();
    ui=Session{};
}
} // garage
