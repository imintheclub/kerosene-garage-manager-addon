#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace rr {
namespace fs = std::filesystem;
using std::string;
constexpr uint32_t build = 1794606036;
constexpr size_t pageSize = 40;
constexpr size_t fileLimit = 1024 * 1024;
constexpr uint32_t dirt = 0x18824E6B, damage = 0xEEBEF1A2;
inline void require(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
std::wstring wide(const string&);
string fold(const string&);
void validateName(const string&);
string guid();
int64_t now();
string hex(uint64_t n, int width = 8);

struct Metadata {
    string id, name, model, display;
    uint64_t key{};
    uint32_t gameBuild = build;
    int64_t created{}, modified{};
    bool favorite{}, complete{};
    size_t partCount{};
};
constexpr size_t maxRig = 17; // trailer plus up to 16 cargo vehicles
struct Record : Metadata {
    std::vector<Record> rig; // first relative to tow vehicle, rest relative to trailer
    float x{},y{},z{},pitch{},roll{},yaw{};
    uint32_t kit{}, preset{};
    std::optional<std::map<uint32_t,uint32_t>> slots;
    std::vector<uint32_t> loose;
    string metadata;
    size_t count() const;
};
string encode(const Record&);
Record decode(const string&);
Metadata summary(const string&);

inline string parent(const string& path) {
    auto slash = path.rfind('/');
    return slash == string::npos ? "" : path.substr(0, slash);
}
inline string leaf(const string& path) { return path.substr(path.rfind('/') + 1); }
inline string join(const string& dir, const string& name) { return dir.empty() ? name : dir + "/" + name; }
inline bool under(const string& dir, const string& path) {
    return dir.empty() || (path.size() > dir.size() && path[dir.size()] == '/' && !path.compare(0,dir.size(),dir));
}
inline int depth(const string& dir) { return dir.empty() ? 0 : 1 + int(std::count(dir.begin(),dir.end(),'/')); }
struct Entry : Metadata {
    string path, folder, lowerName, lowerModel, lowerDisplay;
    uint64_t stamp{}, bytes{};
    bool starred() const { return favorite || folder == "Favorites"; }
};
enum class Sort { Name, Added, Modified, Model };
enum class Scope { Everywhere, Here, Recursive };
struct Query {
    string dir, text;
    Sort sort{};
    Scope scope{};
    size_t page{};
    bool destinations{};
};
struct Folder {
    string path;
    size_t vehicles{};
};
struct Page {
    Query query;
    std::vector<Folder> folders;
    std::vector<Entry> vehicles;
    size_t pages = 1, total{}, skipped{};
};
class Store {
public:
    explicit Store(fs::path base);
    void scan(const std::atomic<bool>* stopping = nullptr);
    Page browse(Query);
    Record load(const Entry&) const;
    std::optional<Entry> collision(const string& dir, const string& name) const;
    void save(const string& dir, Record, const Entry* replace = nullptr);
    void rename(const Entry&, const string&);
    void transfer(const Entry&, const string& to, bool copy);
    void toggleFavorite(const Entry&);
    void recycle(const Entry&);
    void createFolder(const string& dir, const string& name);
    void moveFolder(const Folder&, const string& dir, const string& name);
    void recycleFolder(const Folder&);
private:
    fs::path home, root;
    std::unordered_map<string, Entry> index;
    std::map<string, size_t> folders;
    size_t skipped{};
    bool cached{};
    Query last;
    std::vector<const Entry*> matches;
    std::vector<Folder> dirs;
    fs::path directory(const string&) const;
    void checkFolder(const Folder&) const;
    void update(const string&, const Metadata&);
    void erase(const string&);
    void validateTarget(const string&, const string&, const string& except = {}) const;
    void commit(const string&, const Record&, const Entry* replace);
    void recover(const fs::path&);
};
} // namespace rr
