#include <kiki_host_catalog.h>
#include "cabinet.hpp"
#ifndef KIKI_IC_FIXTURE
#include "transport.hpp"
#endif
#include <cstring>
#include <charconv>

namespace kiki::ic {
std::string credential(bool create) {
    const auto path = directory() / "cabinet.key";
    if (!path.is_absolute()) return {};
    if (create && !fs::exists(path)) save(path, randomHex(32), false);
    const auto token = read(path,64);
    return token.size()==64 && token.find_first_not_of("0123456789abcdef")==std::string::npos
        ? token : std::string{};
}

#ifndef KIKI_IC_FIXTURE
std::string exchange(const std::string& token, const std::string& action, const std::string& body) {
    return post(token,action,body);
}
#endif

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

static int32_t pair(uint32_t action, const std::string& ticket, kiki_host_ic_pair_state& out) {
    Profile profile;
    if (action==KIKI_IC_PROFILE) {
        profile = linked();
        if (profile.uuid.empty()) return KIKI_HOST_NOT_FOUND;
    } else {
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
