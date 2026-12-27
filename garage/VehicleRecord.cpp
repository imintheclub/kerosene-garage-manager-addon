#include "Garage.h"
#include "Json.h"
#include <chrono>
#include <set>
#include <charconv>
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#pragma comment(lib,"ole32.lib")

namespace rr {
std::wstring wide(const string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    require(n > 0, "Invalid UTF-8.");
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), w.data(), n);
    return w;
}
string fold(const string& s) {
    if (s.empty()) return {};
    auto w = wide(s);
    const int n = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr, 0);
    require(n > 0, "Cannot compare names.");
    std::wstring upper(n, 0);
    LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, w.data(), int(w.size()), upper.data(), n, nullptr, nullptr, 0);
    return fs::path(upper).u8string();
}
void validateName(const string& s) {
    require(!s.empty() && wide(s).size() <= 128 && s.back() != ' ' && s.back() != '.' &&
        s.find_first_of("<>:\"/\\|?*") == string::npos &&
        std::none_of(s.begin(),s.end(),[](unsigned char ch) { return ch < 32; }), "Invalid Windows name.");
    auto stem = wide(fold(s.substr(0, s.find('.'))));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    require(stem != L"CON" && stem != L"PRN" && stem != L"AUX" && stem != L"NUL" &&
        stem != L"CONIN$" && stem != L"CONOUT$" && !(stem.size()==4 &&
        (stem.substr(0,3)==L"COM" || stem.substr(0,3)==L"LPT") &&
        std::wstring_view(L"0123456789¹²³").find(stem[3]) != std::wstring::npos), "Reserved Windows name.");
}
string guid() {
    GUID id{};
    require(SUCCEEDED(CoCreateGuid(&id)), "Could not create an ID.");
    wchar_t buf[40]{};
    StringFromGUID2(id,buf,40);
    return fs::path(std::wstring(buf+1,36)).u8string();
}
int64_t now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
string hex(uint64_t value, int width) {
    char s[24];
    snprintf(s, sizeof s, "0x%0*llX", width, value);
    return s;
}

namespace {
using json::Value;
uint64_t hashValue(const string& s, size_t width = 8) {
    uint64_t v{};
    require(s.size() == width+2 && s.substr(0,2)=="0x", "Expected a fixed-width hexadecimal hash.");
    auto end = s.data()+s.size();
    auto r = std::from_chars(s.data()+2,end,v,16);
    require(r.ec==std::errc{} && r.ptr==end, "Invalid hexadecimal hash.");
    return v;
}
int64_t number(const Value& obj,const char* key) {
    double n=obj.n(key,-1);
    require(n>=0 && n<=9007199254740991. && floor(n)==n, "Invalid record number.");
    return int64_t(n);
}
bool boolean(const Value& obj,const char* key) {
    auto v=obj.get(key);
    require(v && v->type==Value::Bool, "Invalid record flag.");
    return v->b;
}
Metadata fields(const Value& obj,bool child=false) {
    std::set<string> keys;
    for (const auto& field : obj.obj)
        require(keys.insert(field.first).second, "Duplicate field.");
    auto version=number(obj,"formatVersion");
    require(version==1 || (!child && version==2), "Unsupported .rrcar version.");
    Metadata m;
    m.id=obj.s("id");
    require(m.id.size()==36, "Invalid vehicle ID.");
    for (size_t i=0; i<m.id.size(); ++i) {
        const bool dash=i==8 || i==13 || i==18 || i==23;
        require(dash ? m.id[i]=='-' : isxdigit((unsigned char)m.id[i])!=0, "Invalid vehicle ID.");
    }
    m.name=obj.s("name");
    validateName(m.name);
    m.model=obj.s("model");
    require(!m.model.empty() && m.model.size()<=64 &&
        m.model.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")==string::npos,
        "Invalid model.");
    m.display=obj.s("display",m.model);
    require(!m.display.empty() && wide(m.display).size()<=128 && m.display.find('\0')==string::npos, "Invalid display name.");
    m.key=hashValue(obj.s("modelKey"),16);
    auto game=number(obj,"gameBuild");
    require(m.key && game && game<=UINT32_MAX, "Invalid build or model key.");
    m.gameBuild=uint32_t(game);
    m.created=number(obj,"created");
    m.modified=number(obj,"modified");
    m.favorite=boolean(obj,"favorite");
    m.complete=boolean(obj,"complete");
    m.partCount=size_t(number(obj,"partCount"));
    require((child || m.partCount>0) && m.partCount<=1536, "Invalid part count.");
    return m;
}
}
size_t Record::count() const {
    size_t n=loose.size();
    if (slots) for (auto [slot,part] : *slots) n+=part!=0;
    return n;
}
static json::Value writeRecord(const Record& r) {
    using V=json::Value;
    V o=V::object();
    o.set("formatVersion",V::number(r.rig.empty()?1:2));
    o.set("id",V::string(r.id));
    o.set("name",V::string(r.name));
    o.set("model",V::string(r.model));
    o.set("display",V::string(r.display.empty()?r.model:r.display));
    o.set("modelKey",V::string(hex(r.key,16)));
    o.set("gameBuild",V::number(r.gameBuild));
    o.set("created",V::number(double(r.created)));
    o.set("modified",V::number(double(r.modified)));
    o.set("favorite",V::boolean(r.favorite));
    o.set("complete",V::boolean(r.complete));
    o.set("partCount",V::number(double(r.count())));
    o.set("kit",V::string(hex(r.kit)));
    o.set("preset",V::string(hex(r.preset)));
    if (r.slots) {
        auto& slots=o.set("slots",V::object());
        for (auto [slot,part] : *r.slots) slots.obj.emplace_back(hex(slot),V::string(hex(part)));
    }
    auto& a=o.set("looseParts",V::array());
    for (auto part : r.loose) a.arr.push_back(V::string(hex(part)));
    if (!r.metadata.empty()) require(json::parse(r.metadata,&o.set("metadata",V::object())), "Invalid metadata.");
    if (!r.rig.empty()) {
        auto& rig=o.set("rig",V::array());
        for (auto& child:r.rig) {
            require(child.rig.empty(),"Nested trailer.");
            auto item=writeRecord(child);
            auto& pose=item.set("pose",V::array());
            for (float n:{child.x,child.y,child.z,child.pitch,child.roll,child.yaw})
                pose.arr.push_back(V::number(n));
            rig.arr.push_back(std::move(item));
        }
    }
    return o;
}
string encode(const Record& r) { return json::write(writeRecord(r)); }
static Record readRecord(const json::Value& obj,bool child) {
    Record r;
    static_cast<Metadata&>(r)=fields(obj,child);
    auto rig=obj.get("rig");
    require((number(obj,"formatVersion")==2)==bool(rig),"Invalid trailer format.");
    if (rig) {
        require(rig->type==Value::Array && !rig->arr.empty() && rig->arr.size()<=maxRig,"Invalid trailer list.");
        for (auto& item:rig->arr) {
            auto c=readRecord(item,true);
            require(c.gameBuild==r.gameBuild && (!r.complete || c.complete),"Inconsistent trailer record.");
            r.rig.push_back(std::move(c));
        }
    }
    if (child) {
        auto& pose=obj.list("pose");
        require(pose.size()==6,"Invalid trailer position.");
        size_t i=0;
        for (auto p:{&r.x,&r.y,&r.z,&r.pitch,&r.roll,&r.yaw}) {
            auto& n=pose[i++];
            require(n.type==Value::Number && std::abs(n.num)<=(i<=3?40:7),"Invalid trailer transform.");
            *p=float(n.num);
        }
    }
    r.kit=uint32_t(hashValue(obj.s("kit")));
    r.preset=uint32_t(hashValue(obj.s("preset")));
    std::set<uint32_t> parts;
    if (auto slots=obj.get("slots")) {
        require(slots->type==json::Value::Object && slots->obj.size()<=512, "Invalid slot map.");
        r.slots.emplace();
        for (const auto& [key,v] : slots->obj) {
            auto slot=uint32_t(hashValue(key)), part=uint32_t(hashValue(v.str));
            require(slot && slot!=dirt && slot!=damage && r.slots->emplace(slot,part).second, "Invalid or duplicate slot.");
            if (part) require(parts.insert(part).second,"Duplicate part.");
        }
    }
    require(!r.complete || (r.kit && r.slots && !r.slots->empty()), "Incomplete slot data.");
    auto list=obj.get("looseParts");
    require(list && list->type==json::Value::Array && list->arr.size()<=1024, "Invalid loose parts.");
    for (const auto& v : list->arr) {
        auto part=uint32_t(hashValue(v.str));
        require(part && parts.insert(part).second, "Invalid or duplicate loose part.");
        r.loose.push_back(part);
    }
    require(r.count()==r.partCount,"Part count mismatch.");
    if (auto data=obj.get("metadata")) {
        require(data->type==json::Value::Object,"Invalid metadata.");
        r.metadata=json::write(*data,false);
    }
    return r;
}
Record decode(const string& s) {
    json::Value obj;
    require(s.size()<=fileLimit && json::parse(s,&obj), "Malformed .rrcar JSON.");
    return readRecord(obj,false);
}
Metadata summary(const string& s) {
    // Read the small prefix our writer emits. No construction of slot or part
    // objects for normal listings. Reordered JSON from an editor is still valid.
    auto i=s.find(",\n  \"kit\":");
    json::Value obj;
    if (i!=string::npos && json::parse(s.substr(0,i)+"}",&obj) && obj.get("partCount")) return fields(obj);
    require(json::parse(s,&obj), "Malformed .rrcar header.");
    return fields(obj);
}
} // namespace rr
