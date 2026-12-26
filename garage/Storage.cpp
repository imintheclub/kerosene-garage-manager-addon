#include "Garage.h"
#define NOMINMAX
#include <windows.h>

namespace rr {
namespace {
constexpr char seed[] =
#include "../build/Seed.inc"
;
struct Handle {
    HANDLE value;
    explicit Handle(HANDLE h) : value(h) {}
    Handle(const Handle&) = delete;
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
DWORD attributes(const fs::path& p) {
    const auto a=GetFileAttributesW(p.c_str());
    if (a==INVALID_FILE_ATTRIBUTES) {
        auto err=GetLastError();
        require(err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND, "Cannot check garage path.");
    } else require(!(a & FILE_ATTRIBUTE_REPARSE_POINT), "Links are not allowed in the garage.");
    return a;
}
void folder(const fs::path& dir, bool create=false) {
    auto a=attributes(dir);
    if (a==INVALID_FILE_ATTRIBUTES && create) {
        require(CreateDirectoryW(dir.c_str(),nullptr)!=FALSE,"Cannot create directory.");
        a=attributes(dir);
    }
    require(a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY),"Folder missing. Refresh the garage.");
}
uint64_t timestamp(FILETIME time) { return uint64_t(time.dwHighDateTime)<<32 | time.dwLowDateTime; }
struct File {
    Handle handle;
    uint64_t stamp, bytes;
    explicit File(const fs::path& p) : handle(CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
        OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)) {
        BY_HANDLE_FILE_INFORMATION info{};
        require(handle.value!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(handle.value,&info) &&
            !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) &&
            info.nNumberOfLinks==1 && !info.nFileSizeHigh && info.nFileSizeLow<=fileLimit, "Unsafe, missing, locked or oversized file.");
        stamp=timestamp(info.ftLastWriteTime);
        bytes=info.nFileSizeLow;
    }
    string read(bool headerOnly=false) const {
        DWORD size=DWORD(bytes);
        DWORD n=0;
        const DWORD first=headerOnly ? std::min(size,2048ul) : size;
        string s(first,0);
        require(ReadFile(handle.value,s.data(),first,&n,nullptr) && n==first,"Could not read vehicle.");
        if (first<size) {
            if (s.find(",\n  \"kit\":")!=string::npos) return s;
            s.resize(size);
            require(ReadFile(handle.value,s.data()+first,size-first,&n,nullptr) && n==size-first,"Short vehicle read.");
        }
        return s;
    }
    void check(const Entry& e) const {
        require(stamp==e.stamp && bytes==e.bytes,"File changed in Explorer. Refresh first.");
    }
};
void move(const fs::path& from,const fs::path& to) {
    require(attributes(to)==INVALID_FILE_ATTRIBUTES,"That name is already in use.");
    require(MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Could not move file or folder. Check permissions.");
}
void atomicWrite(const fs::path& dest,const string& bytes,const Entry* old=nullptr) {
    auto tmp=dest.parent_path()/wide(".rr-"+guid()+".tmp");
    bool staged=false;
    try {
        {
            Handle file(CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            require(file.value!=INVALID_HANDLE_VALUE,"Cannot start writing. Check permissions.");
            staged=true;
            DWORD written=0;
            require(WriteFile(file.value,bytes.data(),DWORD(bytes.size()),&written,nullptr) &&
                    written==bytes.size() && FlushFileBuffers(file.value),"Write failed. Original preserved.");
        }
        if (old) {
            File(dest).check(*old);
            require(MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING)!=FALSE,
                "Could not commit changes. Original preserved.");
        } else move(tmp,dest);
    } catch (...) {
        if (staged) DeleteFileW(tmp.c_str()); // only this call's private staging file
        throw;
    }
}
}
Store::Store(fs::path base) {
    // Even legal 128-character names can exceed MAX_PATH at the second level.
    auto path=fs::absolute(base).lexically_normal().native();
    if (path.compare(0,4,L"\\\\?\\")!=0) {
        if (path.compare(0,2,L"\\\\")==0) path=L"\\\\?\\UNC\\"+path.substr(2);
        else path=L"\\\\?\\"+path;
    }
    home=path;
    root=home/L"Garage";
}
fs::path Store::directory(const string& path) const {
    folder(home);
    folder(root);
    if (path.empty()) return root;
    require(depth(path)<=2,"Maximum folder depth is two.");
    auto dir=root;
    size_t at=0;
    for (;;) {
        auto end=path.find('/',at);
        auto part=path.substr(at,end-at);
        validateName(part);
        dir/=wide(part);
        folder(dir);
        if (end==string::npos) return dir;
        at=end+1;
    }
}
void Store::scan(const std::atomic<bool>* stopping) {
    folder(home,true);
    folder(root,true);
    folder(root/L"Favorites",true);
    const auto marker=root/L".rr-initialized";
    if (attributes(marker)==INVALID_FILE_ATTRIBUTES) {
        bool fresh=true;
        for (const auto& item : fs::directory_iterator(root))
            if (item.path().filename()!=L"Favorites") fresh=false;
        if (fresh && fs::is_empty(root/L"Favorites")) {
            auto r=decode(seed);
            atomicWrite(root/L"Favorites"/wide(r.name+".rrcar"),seed);
        }
        atomicWrite(marker,"Rare Rides garage 1\n");
        SetFileAttributesW(marker.c_str(),FILE_ATTRIBUTE_HIDDEN);
    }
    cached=false;
    matches.clear();
    dirs.clear();
    index.clear();
    folders.clear();
    skipped=0;
    folders[""]=0;
    auto visit=[&](auto&& self,const string& path)->void {
        for (auto& item : fs::directory_iterator(directory(path))) {
            if (stopping && stopping->load()) return;
            try {
                auto filename=item.path().filename().u8string();
                if (path.empty() && fold(filename)=="FAVORITES") filename="Favorites";
                auto rel=join(path,filename);
                auto a=attributes(item.path());
                if (a==INVALID_FILE_ATTRIBUTES) continue;
                if (a&FILE_ATTRIBUTE_DIRECTORY) {
                    if (depth(rel)>2) { ++skipped; continue; }
                    validateName(filename);
                    folders[rel]=0;
                    self(self,rel);
                } else if (fold(item.path().extension().u8string())==".RRCAR") {
                    validateName(item.path().stem().u8string());
                    File file(item.path());
                    auto data=summary(file.read(true));
                    Entry e;
                    static_cast<Metadata&>(e)=std::move(data);
                    e.path=rel; e.folder=path;
                    e.bytes=file.bytes; e.stamp=file.stamp;
                    e.lowerName=fold(e.name); e.lowerModel=fold(e.model); e.lowerDisplay=fold(e.display);
                    index.emplace(rel,std::move(e));
                    for (auto d=path; !d.empty(); d=parent(d)) ++folders[d];
                }
            } catch (const std::exception&) { ++skipped; }
        }
    };
    visit(visit,"");
}
void Store::erase(const string& path) {
    cached=false;
    if (index.erase(path))
        for (auto d=parent(path); !d.empty(); d=parent(d)) --folders.at(d);
}
void Store::update(const string& path,const Metadata& m) {
    Entry e;
    static_cast<Metadata&>(e)=m;
    e.folder=parent(path);
    File file(directory(e.folder)/wide(leaf(path)));
    e.bytes=file.bytes; e.stamp=file.stamp; e.path=path;
    e.lowerName=fold(e.name); e.lowerModel=fold(e.model); e.lowerDisplay=fold(e.display);
    erase(path);
    index.emplace(path,std::move(e));
    for (auto d=parent(path); !d.empty(); d=parent(d)) ++folders[d];
}
Record Store::load(const Entry& e) const {
    require(index.count(e.path) && index.at(e.path).id==e.id && parent(e.path)==e.folder,"Stale selection. Refresh first.");
    File file(directory(e.folder)/wide(leaf(e.path)));
    file.check(e);
    auto r=decode(file.read());
    require(r.id==e.id && r.name==e.name && r.key==e.key && r.modified==e.modified,"File changed. Refresh first.");
    return r;
}
std::optional<Entry> Store::collision(const string& dir,const string& name) const {
    validateName(name);
    const auto key=fold(name);
    for (const auto& [path,e] : index) if (e.folder==dir && e.lowerName==key) return e;
    return {};
}
void Store::validateTarget(const string& dir,const string& name,const string& except) const {
    require(folders.count(dir)!=0,"Select an existing folder.");
    auto conflict=collision(dir,name);
    require(!conflict || conflict->path==except,"Name already used in this folder.");
}
void Store::commit(const string& path,const Record& r,const Entry* old) {
    auto text=encode(r);
    auto valid=decode(text);
    auto dest=directory(parent(path))/wide(leaf(path));
    if (old) load(*old);
    atomicWrite(dest,text,old);
    update(path,valid);
}
void Store::save(const string& dir,Record r,const Entry* old) {
    require(r.gameBuild==build,"Unsupported capture build.");
    r.modified=now();
    if (old) {
        auto original=load(*old);
        require(original.gameBuild==build && dir==old->folder,"Cannot overwrite this build.");
        require(r.complete,"Incomplete capture. Use Save As with a new name.");
        r.id=old->id; r.created=old->created; r.name=old->name; r.favorite=old->favorite;
        r.metadata=original.metadata;
        commit(old->path,r,old);
    } else {
        validateTarget(dir,r.name);
        r.id=guid(); r.created=r.modified; r.favorite=false;
        commit(join(dir,r.name+".rrcar"),r,nullptr);
    }
}
void Store::rename(const Entry& e,const string& name) {
    validateTarget(e.folder,name,e.path);
    auto r=load(e);
    r.name=name; r.modified=now();
    auto path=join(e.folder,name+".rrcar");
    if (path==e.path) return commit(path,r,&e);
    auto dir=directory(e.folder);
    auto from=dir/wide(leaf(e.path)), to=dir/wide(leaf(path));
    const bool caseOnly=fold(path)==fold(e.path);
    if (caseOnly) require(MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Rename failed.");
    else move(from,to);
    try {
        auto text=encode(r);
        decode(text);
        atomicWrite(to,text,&e);
    } catch (...) {
        if (!MoveFileExW(to.c_str(),from.c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Rename interrupted. Refresh to locate the original.");
        throw;
    }
    erase(e.path);
    update(path,r);
}
void Store::transfer(const Entry& e,const string& to,bool copy) {
    auto r=load(e);
    validateTarget(to,e.name);
    if (copy) return save(to,r);
    auto path=join(to,leaf(e.path));
    move(directory(e.folder)/wide(leaf(e.path)),directory(to)/wide(leaf(path)));
    erase(e.path);
    update(path,r);
}
void Store::toggleFavorite(const Entry& e) {
    auto r=load(e);
    if (e.folder=="Favorites") {
        validateTarget("",e.name);
        if (r.favorite) {
            r.favorite=false;
            commit(e.path,r,&e);
        }
        auto current=index.at(e.path); return transfer(current,"",false);
    }
    r.favorite=!r.favorite;
    commit(e.path,r,&e);
}
void Store::recover(const fs::path& from) {
    auto bin=home/L"Recycle";
    folder(bin,true);
    auto bucket=bin/wide(std::to_string(now())+"-"+guid());
    folder(bucket,true);
    move(from,bucket/from.filename());
}
void Store::recycle(const Entry& e) {
    load(e);
    recover(directory(e.folder)/wide(leaf(e.path)));
    erase(e.path);
}
void Store::createFolder(const string& dir,const string& name) {
    validateName(name);
    require(depth(dir)<2 && folders.count(dir),"Maximum folder depth is two.");
    auto dest=directory(dir)/wide(name);
    require(attributes(dest)==INVALID_FILE_ATTRIBUTES && CreateDirectoryW(dest.c_str(),nullptr),"Cannot create folder. Check the name.");
    folders[join(dir,name)]=0;
    cached=false;
}
void Store::checkFolder(const Folder& f) const {
    require(!f.path.empty() && f.path!="Favorites" && folders.count(f.path),"Protected or missing folder.");
    size_t total=0;
    auto check=[&](auto&& self,const string& dir)->void {
        for (const auto& item : fs::directory_iterator(directory(dir))) {
            auto path=join(dir,item.path().filename().u8string());
            auto a=attributes(item.path());
            if (a&FILE_ATTRIBUTE_DIRECTORY) {
                require(folders.count(path)!=0,"Unknown subfolder. Inspect in Explorer.");
                self(self,path);
            } else {
                require(index.count(path)!=0,"Unrecognized files in folder. Inspect in Explorer.");
                File(item.path()).check(index.at(path));
                ++total;
            }
        }
    };
    check(check,f.path);
    require(total==f.vehicles,"Folder contents changed. Refresh first.");
}
void Store::moveFolder(const Folder& f,const string& dir,const string& name) {
    validateName(name);
    auto next=join(dir,name);
    require(folders.count(dir) && depth(next)<=2 && !under(f.path,dir) && f.path!=dir,"Invalid destination.");
    for (const auto& item : folders)
        if (under(f.path,item.first)) require(depth(next)<2,"Subfolder would be too deep.");
    checkFolder(f);
    auto dest=directory(dir)/wide(name);
    if (fold(next)==fold(f.path)) require(MoveFileExW(directory(f.path).c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Rename failed.");
    else move(directory(f.path),dest);
    cached=false;
    std::vector<Entry> changed;
    for (const auto& [path,e] : index) if (under(f.path,path)) changed.push_back(e);
    std::vector<string> paths;
    for (auto& [path,count] : folders) if (under(f.path,path) || path==f.path) paths.push_back(path);
    for (auto& e : changed) erase(e.path);
    for (auto& path : paths) {
        folders.erase(path);
        folders[next+path.substr(f.path.size())]=0;
    }
    for (auto& e : changed) {
        e.path=next+e.path.substr(f.path.size());
        e.folder=parent(e.path);
        for (auto d=e.folder; !d.empty(); d=parent(d)) ++folders[d];
        index.emplace(e.path,e);
    }
}
void Store::recycleFolder(const Folder& f) {
    checkFolder(f);
    recover(directory(f.path));
    cached=false;
    for (auto it=index.begin();it!=index.end();) {
        if (under(f.path,it->first)) it=index.erase(it); else ++it;
    }
    if (depth(f.path)==2) folders.at(parent(f.path))-=f.vehicles;
    for (auto it=folders.begin();it!=folders.end();) {
        if (it->first==f.path || under(f.path,it->first)) it=folders.erase(it); else ++it;
    }
}
} // namespace rr
