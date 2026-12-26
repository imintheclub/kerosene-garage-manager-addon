#include "Garage.h"

namespace rr {
Page Store::browse(Query q) {
    if (!folders.count(q.dir)) { q.dir.clear(); q.page=0; }
    if (!cached || q.dir!=last.dir || q.text!=last.text || q.sort!=last.sort ||
            q.scope!=last.scope || q.destinations!=last.destinations) {
        cached=false;
        matches.clear();
        dirs.clear();
        const auto term=fold(q.text);
        if (term.empty() || q.destinations) {
            for (const auto& [path,n] : folders)
                if (q.destinations || (!path.empty() && parent(path)==q.dir)) dirs.push_back({path,n});
            std::sort(dirs.begin(),dirs.end(),[](const Folder& a,const Folder& b) {
                if (a.path.empty()!=b.path.empty()) return a.path.empty();
                if ((a.path=="Favorites")!=(b.path=="Favorites")) return a.path=="Favorites";
                return fold(a.path)<fold(b.path);
            });
        }
        if (!q.destinations) for (const auto& [path,e] : index) {
            const bool here=e.folder==q.dir || (q.dir=="Favorites" && e.starred());
            if (term.empty()) {
                if (!here) continue;
            } else {
                if (q.scope==Scope::Here && !here) continue;
                if (q.scope==Scope::Recursive && !here && !under(q.dir,path)) continue;
                if (e.lowerName.find(term)==string::npos && e.lowerModel.find(term)==string::npos &&
                    e.lowerDisplay.find(term)==string::npos) continue;
            }
            matches.push_back(&e);
        }
        std::sort(matches.begin(),matches.end(),[&](const Entry* a,const Entry* b) {
            if (q.sort==Sort::Modified && a->modified!=b->modified) return a->modified>b->modified;
            if (q.sort==Sort::Added && a->created!=b->created) return a->created>b->created;
            if (q.sort==Sort::Model && a->lowerModel!=b->lowerModel) return a->lowerModel<b->lowerModel;
            if (a->lowerName!=b->lowerName) return a->lowerName<b->lowerName;
            return a->path<b->path;
        });
        last=q;
        cached=true;
    }
    Page result;
    result.total=matches.size();
    result.skipped=skipped;
    // Up to 40 folders and 40 cars. Large folder lists get their own leading
    // pages so a collection with thousands of directories also stays bounded.
    const size_t leading=dirs.empty()?0:(dirs.size()-1)/pageSize;
    result.pages=leading+std::max(size_t(1),(matches.size()+pageSize-1)/pageSize);
    q.page=std::min(q.page,result.pages-1);
    result.query=q;
    if (q.page<=leading) {
        const size_t start=q.page*pageSize;
        result.folders.assign(dirs.begin()+start,dirs.begin()+std::min(start+pageSize,dirs.size()));
    }
    if (q.page>=leading) {
        const size_t start=(q.page-leading)*pageSize;
        for (size_t i=start; i<std::min(start+pageSize,matches.size()); ++i) result.vehicles.push_back(*matches[i]);
    }
    return result;
}
} // namespace rr
