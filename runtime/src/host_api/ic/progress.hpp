// Private player progress. The game handler only reads local files and
// enqueues committed gameplay changes. Connection owns all network I/O.
#pragma once
#include "store.hpp"
#include <charconv>
#include <map>
#include <set>

namespace kiki::ic::progress {
constexpr size_t payloadLimit = 196608;
constexpr size_t snapshotLimit = 2097152 + 8192;
inline bool model(const std::string& value) {
    return !value.empty() && value.size() <= 100 &&
           value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == value.npos;
}
inline bool slot(const std::string& value) {
    return value=="properties" || value=="default" ||
        (value.size()==64 && value.find_first_not_of("0123456789abcdef")==value.npos);
}
struct Entry {
    std::string revision="0", data;
};
using Snapshot=std::map<std::string,Entry>;

inline fs::path area(const std::string& owner) { return directory()/"online-progress"/owner; }
inline fs::path snapshotFile(const std::string& owner,const std::string& player,const std::string& game) {
    return area(owner)/player/(game+".snapshot");
}
inline std::string prefix(const std::string& player,const std::string& game) {
    return "saves\t"+player+"\t"+game+"\n";
}
inline std::string encode(const Snapshot& entries,const std::string& player,const std::string& game) {
    auto out=prefix(player,game);
    for (const auto& [key,entry]:entries)
        out+=key+"\t"+entry.revision+"\t"+std::to_string(entry.data.size())+"\n"+entry.data;
    return out;
}
// Lengths are bytes, not characters. Never cache part of a response.
inline bool decode(const std::string& data,const std::string& player,const std::string& game,Snapshot& entries) {
    const auto header=prefix(player,game);
    if (data.size()>snapshotLimit || data.compare(0,header.size(),header) || data.find('\0')!=data.npos) return false;
    Snapshot result;
    for (size_t at=header.size();at<data.size();) {
        const auto end=data.find('\n',at);
        if (end==data.npos || end-at>110 || result.size()>=64) return false;
        const auto fields=split(data.substr(at,end-at),4);
        if (fields.size()!=3 || !slot(fields[0]) || !token32(fields[1])) return false;
        size_t size=0;
        const auto& n=fields[2];
        const auto rc=std::from_chars(n.data(),n.data()+n.size(),size);
        at=end+1;
        if (rc.ec!=std::errc{} || rc.ptr!=n.data()+n.size() || size<2 || size>payloadLimit ||
            size>data.size()-at || data[at]!='{' || data[at+size-1]!='}') return false;
        if (!result.emplace(fields[0],Entry{fields[1],data.substr(at,size)}).second) return false;
        at+=size;
    }
    entries=std::move(result);
    return true;
}

struct Change {
    std::string player,login,game,key,base,revision,data;
    std::string message() const {
        return player+"\t"+login+"\t"+game+"\t"+key+"\t"+base+"\t"+revision+"\n"+data;
    }
    static bool parse(const std::string& text,const std::string& id,Change& out) {
        const auto line=text.find('\n');
        if (line==text.npos || line>320 || text.size()-line-1>payloadLimit || text.size()<line+3 ||
            text[line+1]!='{' || text.back()!='}' || text.find('\0')!=text.npos) return false;
        const auto f=split(text.substr(0,line),7);
        if (f.size()!=6 || !identifier(f[0]) || !token32(f[1]) || !model(f[2]) || !slot(f[3]) ||
            (f[4]!="0" && !token32(f[4])) || f[5]!=id || !token32(id) || f[4]==id) return false;
        out={f[0],f[1],f[2],f[3],f[4],f[5],text.substr(line+1)};
        return out.message()==text;
    }
};
inline fs::path pendingFile(const std::string& owner,const std::string& revision) {
    return area(owner)/"outbox"/(revision+".save");
}
using Pending=std::map<std::string,Change>;
inline Pending pending(const std::string& owner) {
    Pending result;
    std::error_code ec;
    for (const auto& file:fs::directory_iterator(area(owner)/"outbox",ec)) {
        if (file.path().extension()!=".save") continue;
        Change change;
        const auto id=file.path().stem().string();
        if (Change::parse(read(file.path(),payloadLimit+321),id,change)) result.emplace(id,std::move(change));
    }
    return result;
}

// Pin the starting revisions for this login. A refresh from another table
// cannot turn an old in-progress game into an edit of a newer remote save.
inline Snapshot begin(const std::string& owner,const std::string& player,const std::string& game) {
    Snapshot active;
    if (!identifier(owner) || !identifier(player) || !model(game)) return active;
    const auto changes=pending(owner);
    decode(read(snapshotFile(owner,player,game),snapshotLimit),player,game,active);
    std::map<std::pair<std::string,std::string>,const Change*> next;
    std::set<std::string> keys;
    for (const auto& [id,c]:changes) {
        if (c.player!=player || c.game!=game) continue;
        next.emplace(std::make_pair(c.key,c.base),&c);
        keys.insert(c.key);
    }
    // Replay only descendants of the same slot's cached remote revision.
    for (const auto& key:keys) {
        auto version=active.count(key) ? active.at(key).revision : "0";
        while (true) {
            auto it=next.find({key,version});
            if (it==next.end()) break;
            const auto& c=*it->second;
            active[key]={c.revision,c.data};
            version=c.revision;
            next.erase(it);
        }
    }
    return active;
}
inline bool enqueue(Snapshot& active,const std::string& owner,const std::string& player,
                    const std::string& login,const std::string& game,const std::string& key,const std::string& data) {
    if (!identifier(owner) || !identifier(player) || !token32(login) || !model(game) || !slot(key) ||
        !online() || linked().uuid!=owner || data.size()<2 || data.size()>payloadLimit ||
        data.front()!='{' || data.back()!='}' || data.find('\0')!=data.npos) return false;
    const auto it=active.find(key);
    if (it!=active.end() && it->second.data==data) return true;
    const auto nonce=randomHex(16);
    const Change c{player,login,game,key,it==active.end()?"0":it->second.revision,nonce,data};
    if (nonce.empty() || !save(pendingFile(owner,nonce),c.message(),false)) return false;
    active[key]={nonce,data};
    return true;
}
} // namespace kiki::ic::progress
