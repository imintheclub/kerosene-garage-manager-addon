#include "../garage/Garage.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#define NOMINMAX
#include <windows.h>
using namespace rr;
namespace {
template<class F> void rejects(F f) {
    bool caught=false;
    try { f(); } catch(const std::exception&) { caught=true; }
    assert(caught);
}
template<class F> double timeIt(F f) {
    auto t=std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
}
Query at(string path,string term="",Scope scope=Scope::Everywhere) {
    Query q; q.dir=path; q.text=term; q.scope=scope; return q;
}
Entry first(Store& store,string dir="") { return store.browse(at(dir)).vehicles.at(0); }
void tests(const fs::path& base) {
    Store store(base);
    store.scan();
    auto root=base/"Garage";
    auto page=store.browse({});
    assert(!page.total && page.folders.size()==1 && page.folders[0].path=="Favorites");
    auto seed=store.load(first(store,"Favorites"));
    assert(seed.name=="BRG Comet '88 Widebody" && seed.key==0xD13C87879EDBAE35ull);
    assert(seed.kit==0x2F249BB7 && seed.slots->size()==1 && seed.slots->at(0x9BBFB64C)==0x6840FEC1);
    assert(seed.loose.size()==173 && seed.count()==174 && !seed.complete);
    assert(std::find(seed.loose.begin(),seed.loose.end(),0x58B554BCu)==seed.loose.end());
    store.scan();
    assert(store.browse(at("Favorites")).total==1);
    store.toggleFavorite(first(store,"Favorites"));
    store.scan();
    assert(!store.browse(at("Favorites")).total && first(store).id==seed.id);
    store.recycle(first(store));
    Store s(base); s.scan();
    assert(s.browse(at("", "comet")).total==0);
    Record r=seed; r.slots.reset(); r.loose={1,0x13337};
    assert(!decode(encode(r)).slots);
    r.slots.emplace(); r.slots->emplace(2u,0u); r.slots->emplace(3u,4u);
    r.metadata=R"({"note":"test"})";
    r.complete=true;
    auto text=encode(r);
    assert(text.find("\"0x00000002\": \"0x00000000\"")!=string::npos);
    auto restored=decode(text);
    assert(restored.slots==r.slots && restored.loose==r.loose && restored.metadata==r.metadata && restored.key==seed.key);
    rejects([&]{ decode(text+"x"); });
    rejects([&]{ decode(text.substr(0,text.size()/2)); });
    rejects([&]{ auto z=r; z.loose.push_back(1); decode(encode(z)); });
    rejects([&]{ auto z=r; z.slots.reset(); decode(encode(z)); });
    rejects([&]{ auto bad=text; bad.replace(bad.find("0xD13"),4,"0x?f"); decode(bad); });
    rejects([&]{ auto bad=text; bad.replace(bad.find("Version\": 1"),11,"Version\": 2"); decode(bad); });
    for (auto name:{"..","bad.","bad ","NUL.ini","con","CoM2","Lpt¹","a/b","a\\b","C:","x?","a|","<bad>","*"}) {
        rejects([&]{ s.createFolder("",name); });
    }
    rejects([&]{s.createFolder("../","bad");});
    s.createFolder("","Zürich"); s.createFolder("Zürich","東京");
    const string nested="Zürich/東京";
    rejects([&]{s.createFolder(nested,"too deep");});
    s.createFolder("","Another");
    r.name="Grün 绿色 🚗";
    s.save(nested,r);
    auto e=first(s,nested);
    rejects([&]{s.save(nested,r);});
    auto duplicate=r; duplicate.name="GRÜN 绿色 🚗";
    rejects([&]{s.save(nested,duplicate);});
    assert(s.browse(at("Zürich","grün",Scope::Here)).total==0);
    assert(s.browse(at("Zürich","GRÜ",Scope::Recursive)).total==1);
    assert(s.browse(at("Another","MeTrEt")).total==1);
    s.toggleFavorite(e);
    auto fav=first(s,"Favorites"); assert(fav.id==e.id);
    s.rename(fav,"Example");
    assert(first(s,"Favorites").name=="Example");
    s.transfer(first(s,nested),"",false);
    assert(first(s).id==e.id && first(s,"Favorites").id==e.id);
    s.transfer(first(s),"Another",true);
    assert(first(s,"Another").id!=e.id && s.browse(at("Favorites")).total==1);
    rejects([&]{s.transfer(first(s),"Another",false);});
    e=first(s);
    auto bad=r; bad.complete=false;
    rejects([&]{ s.save("",bad,&e); });
    r.loose.push_back(5); s.save("",r,&e);
    assert(first(s).id==e.id && s.load(first(s,"Favorites")).loose==r.loose);
    e=first(s);
    auto file=root/"Example.rrcar";
    HANDLE lock=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    assert(lock!=INVALID_HANDLE_VALUE);
    auto next=r; next.loose.push_back(6);
    rejects([&]{ s.save("",next,&e); });
    CloseHandle(lock);
    assert(s.load(e).loose==r.loose);
    std::ofstream(root/"interrupted.tmp")<<"partial";
    std::ofstream(root/"bad.rrcar")<<"{broken";
    std::ofstream(root/"external.rrcar")<<text;
    fs::create_directories(root/wide(nested)/"extra");
    std::error_code linkError;
    fs::create_hard_link(file,root/"unsafe.rrcar",linkError);
    if (linkError) std::cout<<"Hard link creation unavailable in this environment.\n";
    s.scan(); assert(s.browse({}).skipped>=(linkError?2u:4u));
    rejects([&]{s.moveFolder({"Zürich",0},"","renamed");});
    fs::remove(root/"unsafe.rrcar"); fs::remove(root/wide(nested)/"extra");
    s.scan();
    assert(s.browse({}).total==2 && s.browse({}).skipped==1);
    rejects([&]{s.moveFolder({"Zürich",0},"Another","Z");});
    s.moveFolder({"Zürich",0},"","New");
    s.moveFolder({"Another",1},"New","Moved");
    assert(first(s,"New/Moved").name=="Example");
    rejects([&]{s.recycleFolder({"New",0});});
    rejects([&]{s.recycleFolder({"Favorites",0});});
    s.recycleFolder({"New",1});
    assert(!fs::exists(root/"New") && s.browse(at("","Example")).total==1);
    bool recovered=false;
    for(auto& bucket:fs::directory_iterator(base/"Recycle")) {
        auto old=bucket.path()/"New";
        if (fs::exists(old)) { fs::rename(old,root/"Recovered"); recovered=true; }
    }
    assert(recovered);
    Store again(base); again.scan();
    assert(again.browse(at("","Example")).total==2 && first(again,"Recovered/Moved").name=="Example");
    assert(again.browse(at("Favorites")).total==1);
    auto stale=again.collision("","Example").value();
    std::ofstream(file,std::ios::app)<<" ";
    rejects([&]{again.save("",r,&stale);});
    rejects([&]{again.recycle(stale);});
    again.scan();
    auto current=again.collision("","Example").value();
    assert(again.load(current).id==e.id);
    fs::remove(file);
    rejects([&]{again.load(current);});
    rejects([&]{again.save("",r,&current);});
    std::ofstream(root/"unindexed.rrcar")<<"unindexed";
    auto conflict=r; conflict.name="unindexed";
    rejects([&]{again.save("",conflict);});
    assert(fs::file_size(root/"unindexed.rrcar")==9);
    auto corruptText=encode(r);
    std::ofstream(root/"invalid-tail.rrcar",std::ios::binary)<<corruptText.substr(0,corruptText.size()-20);
    again.scan();
    for (const auto& vehicle:again.browse({}).vehicles) if (vehicle.path=="invalid-tail.rrcar") {
        rejects([&]{again.load(vehicle);});
        rejects([&]{again.save("",r,&vehicle);});
    }
    std::cout<<"PASS storage, schema, seed, indexing, recovery, restart, stale selections and invalid paths.\n";
}
void benchmark(const fs::path& base) {
    Store s(base); s.scan();
    auto r=s.load(first(s,"Favorites"));
    r.name="Synthetic 00000";
    const auto json=encode(r);
    std::cout<<"Generating 10000 records ("<<json.size()<<" bytes each) in isolated build directory.\n";
    for(int i=0;i<10000;++i) {
        string text=json;
        auto serial=std::to_string(100000+i).substr(1);
        text.replace(text.find("Synthetic ")+10,5,serial);
        text.replace(text.find(r.id),36,guid());
        text.replace(text.find(std::to_string(r.created)),13,std::to_string(r.created+i));
        text.replace(text.find(std::to_string(r.modified),text.find("\"modified\"")),13,std::to_string(r.modified+10000-i));
        if (i==500) text.replace(text.find("cometretro"),10,"banshee");
        std::ofstream out(base/"Garage"/(serial+".rrcar"),std::ios::binary);
        assert(out<<text);
    }
    double scan=timeIt([&]{s.scan();});
    Page page;
    double open=timeIt([&]{page=s.browse({});});
    assert(page.total==10000 && page.pages==250 && page.vehicles.size()==40 && !page.skipped);
    double search=timeIt([&]{page=s.browse(at("","SYntHeTic"));});
    assert(page.total==10000);
    double paging=timeIt([&]{
        for(int i=0;i<2500;++i) {
            auto q=page.query; q.page=i%250;
            page=s.browse(q);
            assert(page.vehicles.size()==40);
        }
    });
    assert(page.vehicles.back().name=="Synthetic 09999");
    auto q=Query{};
    q.sort=Sort::Added; assert(s.browse(q).vehicles[0].name=="Synthetic 09999");
    q.sort=Sort::Modified; assert(s.browse(q).vehicles[0].name=="Synthetic 00000");
    q.sort=Sort::Model; assert(s.browse(q).vehicles[0].model=="banshee");
    std::cout<<"PASS 10000 vehicles. Scan "<<scan<<" ms, open "<<open<<" ms, search "<<search
        <<" ms, cached page mean "<<paging/2500<<" ms. All sort orders passed.\n";
}
}
int main(int argc,char**) try {
    std::cout<<std::unitbuf;
    const auto buildDir=fs::canonical("build");
    const auto tmp=buildDir/wide("rr-tests-"+guid());
    assert(fs::create_directory(tmp));
    tests(tmp/"small");
    if (argc==1) benchmark(tmp/"large");
    assert(fs::canonical(tmp).parent_path()==buildDir && tmp.filename().u8string().find("rr-tests-")==0);
    fs::remove_all(tmp);
} catch (const std::exception& ex) { std::cerr<<ex.what()<<"\n"; return 1; }
