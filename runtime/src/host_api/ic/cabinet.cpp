#include <kiki_host_catalog.h>
#include "cabinet.hpp"
#include "players.hpp"
#ifndef KIKI_IC_FIXTURE
#include "transport.hpp"
#endif
#include <cstring>
#include <charconv>
#include <set>

namespace kiki::ic {
std::string credential(bool create) {
    const auto path = directory() / "cabinet.key";
    if (!path.is_absolute()) return {};
    if (create && !fs::exists(path)) save(path, randomHex(32), false);
    const auto token = read(path,64);
    return token.size()==64 && token.find_first_not_of("0123456789abcdef")==std::string::npos
        ? token : std::string{};
}

bool remoteGame(const std::string& game) {
    // Catalog IDs are exact model names. The host catalog is immutable.
    static const auto games = [] {
        std::set<std::string> ids;
        for (uint32_t index=0;;++index) {
            kiki_host_profile p{};
            p.size=sizeof(p);
            p.abi=KIKI_HOST_ABI;
            const auto rc=kiki_host_profile_at(index,&p);
            if (rc==KIKI_HOST_END) return ids;
            if (rc!=KIKI_HOST_OK || !p.system_id || !p.game_id) return std::set<std::string>{};
            if (std::strcmp(p.system_id,"spike2")) continue;
            std::string id=p.game_id;
            ids.insert(id);
            if (id.size()>8 && id.compare(id.size()-8,8,"_PREMIUM")==0)
                ids.insert(id.substr(0,id.size()-8)+"_PRE");
        }
    }();
    return games.count(game)!=0;
}

#ifndef KIKI_IC_FIXTURE
std::string exchange(const std::string& token, const std::string& action, const std::string& body) {
    return post(token,action,body);
}
#endif

// Older servers and cached account histories can still contain local-only games.
static std::string remoteRows(const std::string& data) {
    std::istringstream input(data);
    std::string row, result;
    while (std::getline(input,row)) {
        const auto tab=row.find('\t');
        if (tab!=row.npos && remoteGame(row.substr(0,tab))) result+=row+"\n";
    }
    return result;
}

// Cache the optional cabinet label separately so older readers can still
// open the five-field offline profile and a game scan can refresh that profile.
static std::string label(const std::string& uuid) {
    auto value=read(directory()/"cabinet.name",200);
    if (value.compare(0,37,uuid+"\t") || value.find_first_of("\r\n")!=std::string::npos ||
        value.find('\0')!=std::string::npos) return {};
    return value.substr(37);
}

static bool seconds(const std::string& text, uint32_t& value) {
    const char* end = text.data()+text.size();
    auto result = std::from_chars(text.data(),end,value);
    return result.ec==std::errc{} && result.ptr==end && value && value<=120;
}

static int32_t cabinetTools(uint32_t action, const std::string& argument, kiki_host_ic_pair_state& out) {
    auto done=[&](const char* message) {
        out.state=KIKI_IC_CLOSED;
        std::strcpy(out.message,message);
        return KIKI_HOST_OK;
    };
    if (action==KIKI_IC_MODE || action==KIKI_IC_USE_LOCAL || action==KIKI_IC_USE_ONLINE) {
        if (action!=KIKI_IC_MODE && !save(directory()/"mode",action==KIKI_IC_USE_LOCAL?"local":"online"))
            return KIKI_HOST_IO_ERROR;
        out.seconds=online()?1:0;
        return done(out.seconds ? "Kiki IC" : "Local players");
    }
    if (action==KIKI_IC_RESULTS) {
        const bool account=argument=="paired" || argument=="synced";
        const auto uuid=account ? linked().uuid : argument;
        if (!identifier(uuid)) return KIKI_HOST_NOT_FOUND;
        std::strcpy(out.uuid,uuid.c_str());
        if (argument=="synced" && !online()) return KIKI_HOST_NOT_FOUND;
        if (argument=="synced") {
            const auto token=credential(false);
            if (!token.empty()) {
                const auto reply=exchange(token,"records",uuid);
                if (!online() || linked().uuid!=uuid) return KIKI_HOST_NOT_FOUND;
                if (reply=="unlinked" || reply=="changed") {
                    forgetConnection(uuid);
                    return KIKI_HOST_NOT_FOUND;
                }
                if (reply.compare(0,8,"records\n")==0 && reply.size()<=sizeof(out.avatar)+7 &&
                    reply.find('\0')==std::string::npos) {
                    const auto rows=remoteRows(reply.substr(8));
                    if (rows.size()>=sizeof(out.avatar)) return KIKI_HOST_FAILED;
                    std::strcpy(out.avatar,rows.c_str());
                    return done(*out.avatar ? "Synced with Kiki IC" : "No synced results yet.");
                }
            }
        }
        auto rows=recent(uuid,account,remoteGame);
        if (account) rows=remoteRows(rows);
        if (rows.size()>=sizeof(out.avatar)) return KIKI_HOST_FAILED;
        std::strcpy(out.avatar,rows.c_str());
        if (argument=="synced") return done("Offline. Showing reports saved on this cabinet.");
        return done(rows.empty() ? "No reports yet." : "Latest game reports");
    }
#if defined(KIKI_IC_PLAYER_SERVICE) || defined(KIKI_IC_GAME_FIXTURE)
    if (action>=KIKI_IC_PLAYERS && action<=KIKI_IC_DEFAULT_PLAYER) {
        std::string rows, active;
        if (!localPlayers(static_cast<PlayerAction>(action-KIKI_IC_PLAYERS),argument,rows,active))
            return KIKI_HOST_INVALID;
        if (rows.size()>=sizeof(out.avatar) || active.size()>=sizeof(out.uuid)) return KIKI_HOST_FAILED;
        std::strcpy(out.avatar,rows.c_str());
        std::strcpy(out.uuid,active.c_str());
        return done(!rows.empty() ? "Local players" : active.empty() ? "No local players." : "Standalone player");
    }
#endif
    const char* command=nullptr;
    switch (action) {
    case KIKI_IC_INVITE: command="invite"; break;
    case KIKI_IC_GUESTS: command="guests"; break;
    case KIKI_IC_CLOSE_INVITE: command="stop-inviting"; break;
    case KIKI_IC_REMOVE_GUEST: command="remove-guest"; break;
    case KIKI_IC_SAVE_GUEST: command="save-guest"; break;
    default: return KIKI_HOST_INVALID;
    }
    if (!online()) return done("Switch to Kiki IC to invite players.");
    const auto owner=linked().uuid, token=credential(false);
    if (owner.empty() || token.empty()) return done("Connect this cabinet first.");
    if ((action==KIKI_IC_REMOVE_GUEST || action==KIKI_IC_SAVE_GUEST) && !identifier(argument))
        return KIKI_HOST_INVALID;
    const auto response=exchange(token,command,owner+"\t"+argument);
    if (response=="inactive") return done("Start a table with Kiki IC enabled to invite players.");
    if (response=="testing") return done("Run ROM is for testing only. Start a table to invite players.");
    if (response=="limited") return done("Too many invitations. Please try again later.");
    if (response=="changed") return done("The connection changed. Refresh the guest list.");
    if (response.size()>49152 || response.find('\0')!=std::string::npos) return KIKI_HOST_FAILED;
    const auto header=split(response.substr(0,response.find('\n')));
    if (header.size()!=3 || header[0]!="guests") return KIKI_HOST_IO_ERROR;
    if (header[1]!="-") {
        if (header[1].size()!=4 || header[1].find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789")!=std::string::npos ||
            !seconds(header[2],out.seconds)) return KIKI_HOST_FAILED;
        std::strcpy(out.code,header[1].c_str());
    }
    if (response.find('\n')!=std::string::npos)
        std::strcpy(out.avatar,response.c_str()+response.find('\n')+1);
    return done(out.code[0] ? "Join at ic.kiki-pinball.com" : "Guest access");
}

static int32_t pair(uint32_t action, const std::string& ticket, kiki_host_ic_pair_state& out) {
    if (action>=KIKI_IC_MODE) return cabinetTools(action,ticket,out);
    Profile profile;
    if (action==KIKI_IC_PROFILE) {
        profile = linked();
        if (profile.uuid.empty()) return KIKI_HOST_NOT_FOUND;
    } else {
        // A stale host menu or an in-flight pairing timer may outlive a
        // change made by the other host. Local-only mode takes precedence.
        if (!online() && fs::exists(directory()/"mode")) {
            out.state=KIKI_IC_CLOSED;
            std::strcpy(out.message,"Switch to Kiki IC to manage a connection.");
            return KIKI_HOST_OK;
        }
        const bool begin=action==KIKI_IC_BEGIN || action==KIKI_IC_CONNECT;
        if (!begin && !identifier(ticket)) return KIKI_HOST_INVALID;
        const char* path;
        switch (action) {
        case KIKI_IC_BEGIN: case KIKI_IC_CONNECT: path="begin"; break;
        case KIKI_IC_ACCEPT: path="accept"; break;
        case KIKI_IC_CANCEL: path="cancel"; break;
        case KIKI_IC_CHECK: path="check"; break;
        case KIKI_IC_DISCONNECT:
            if (linked().uuid!=ticket) return KIKI_HOST_NOT_FOUND;
            path="disconnect";
            break;
        default: return KIKI_HOST_INVALID;
        }
        const auto token = credential(begin);
        if (token.empty()) return KIKI_HOST_IO_ERROR;
        auto response = exchange(token,path,begin ? (action==KIKI_IC_CONNECT?"direct":"approval") : ticket);
        if (action==KIKI_IC_DISCONNECT) {
            if (response!="unlinked" && response!="changed") return KIKI_HOST_IO_ERROR;
            if (!forgetConnection(ticket)) return KIKI_HOST_IO_ERROR;
            out.state=KIKI_IC_CLOSED;
            std::strcpy(out.message,response=="changed" ? "Connection changed. No other player was removed." :
                        "Disconnected. Profile, scores and saves kept.");
            return KIKI_HOST_OK;
        }
        if (response=="cancelled" || response=="expired" || response=="limited" || response=="busy" || response=="mode") {
            out.state=KIKI_IC_CLOSED;
            const char* reason=response=="cancelled" ? "Pairing cancelled. Code closed." :
                response=="limited" ? "Code limit reached. Try again within five minutes." :
                response=="mode" ? "Another pairing is open. Cancel it or wait for expiry." :
                response=="busy" ? "No code issued. Try again." :
                "No active request. Code expired or closed. Pair again.";
            std::strcpy(out.message,reason);
            return KIKI_HOST_OK;
        }
        const auto f = split(response);
        if (f.size()==4 && f[0]=="code" && identifier(f[1]) && f[2].size()==4 &&
            f[2].find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789")==std::string::npos &&
            seconds(f[3],out.seconds)) {
            out.state=KIKI_IC_CODE;
            std::strcpy(out.ticket,f[1].c_str());
            std::strcpy(out.code,f[2].c_str());
            return KIKI_HOST_OK;
        }
        if (f.size()==7 && f[0]=="pending" && identifier(f[1]) && seconds(f[6],out.seconds)) {
            profile=Profile::parse(f[1]+"\t"+f[2]+"\t"+f[3]+"\t"+f[4]+"\t"+f[5]);
            if (profile.uuid.empty()) return KIKI_HOST_FAILED;
            out.state=KIKI_IC_PENDING;
            std::strcpy(out.ticket,f[1].c_str());
            profile.uuid.clear();
        } else if ((action==KIKI_IC_ACCEPT || action==KIKI_IC_CHECK || action==KIKI_IC_CONNECT) &&
                   (f.size()==6 || f.size()==7) && f[0]=="linked") {
            const bool named=f.size()==7;
            if (named && (f[6].empty() || f[6].size()>160 || f[6].find_first_of("\r\n")!=std::string::npos ||
                          f[6].find('\0')!=std::string::npos)) return KIKI_HOST_FAILED;
            const auto payload=response.substr(7,named ? response.rfind('\t')-7 : std::string::npos);
            profile=Profile::parse(payload);
            if (profile.uuid.empty() || !save(directory()/"profile",payload)) return KIKI_HOST_IO_ERROR;
            if (named) save(directory()/"cabinet.name",profile.uuid+"\t"+f[6]);
        } else return KIKI_HOST_FAILED;
    }
    if (!out.state) out.state=KIKI_IC_LINKED;
    std::strcpy(out.uuid,profile.uuid.c_str());
    std::strcpy(out.name,profile.name.c_str());
    std::strcpy(out.initials,profile.initials.c_str());
    std::strcpy(out.avatar,profile.avatar.c_str());
    std::strcpy(out.username,profile.username.c_str());
    return KIKI_HOST_OK;
}
} // namespace kiki::ic

int32_t KIKI_HOST_CALL kiki_host_ic_pair(uint32_t action,const char* ticket,kiki_host_ic_pair_state* result) {
    if (!result || result->size!=sizeof(*result) || result->abi!=KIKI_HOST_ABI) return KIKI_HOST_INVALID;
    try {
        kiki_host_ic_pair_state value{};
        value.size=sizeof(value);
        value.abi=KIKI_HOST_ABI;
        const auto rc=kiki::ic::pair(action,ticket?ticket:"",value);
        if (rc==KIKI_HOST_OK) {
            std::string message;
            switch (value.state) {
            case KIKI_IC_CODE:
                message=std::string(value.code) + "   Waiting for a match (" +
                        std::to_string(value.seconds) + "s)   ic.kiki-pinball.com";
                break;
            case KIKI_IC_PENDING:
                message=std::string("Code used. Accept @") + value.username + " (" + value.name +
                        ", " + value.initials + ")?   " + std::to_string(value.seconds) + "s";
                break;
            case KIKI_IC_LINKED: {
                message=std::string("Connected to ")+value.name+" (@"+value.username+", "+value.initials+")";
                const auto name=kiki::ic::label(value.uuid);
                if (!name.empty() && message.size()+name.size()+3<sizeof(value.message)) message+=" - "+name;
                break;
            }
            case KIKI_IC_CLOSED: message=value.message; break;
            }
            if (message.size()>=sizeof(value.message)) return KIKI_HOST_FAILED;
            std::strcpy(value.message,message.c_str());
            *result=value;
        }
        return rc;
    } catch (...) { return KIKI_HOST_INTERNAL; }
}
