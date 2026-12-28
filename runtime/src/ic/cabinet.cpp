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
        static constexpr const char* paths[] = {"","begin","check","accept","cancel"};
        if (action<KIKI_IC_BEGIN || action>KIKI_IC_CANCEL ||
            (action!=KIKI_IC_BEGIN && !identifier(ticket))) return KIKI_HOST_INVALID;
        const auto token = credential(action==KIKI_IC_BEGIN);
        if (token.empty()) return KIKI_HOST_IO_ERROR;
        auto response = exchange(token, paths[action], action==KIKI_IC_BEGIN?"":ticket);
        if (response=="cancelled" || response=="expired") {
            out.state=KIKI_IC_CLOSED;
            return KIKI_HOST_OK;
        }
        if (response=="busy" || response=="limited") return KIKI_HOST_BUSY;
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
        } else if (action==KIKI_IC_ACCEPT && response.compare(0,7,"linked\t")==0) {
            auto data=response.substr(7);
            profile=Profile::parse(data);
            if (profile.uuid.empty() || !save(directory()/"profile",data)) return KIKI_HOST_IO_ERROR;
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
                message=std::string(value.code) + "   ic.kiki-pinball.com > My cabinets" +
                        " (" + std::to_string(value.seconds) + "s)";
                break;
            case KIKI_IC_PENDING:
                message=std::string("Connect ") + value.name + " (@" + value.username +
                        ", " + value.initials + ")?   " + std::to_string(value.seconds) + "s";
                break;
            case KIKI_IC_LINKED: message=std::string("Paired with @")+value.username; break;
            default: message="Pairing cancelled or expired."; break;
            }
            if (message.size()>=sizeof(value.message)) return KIKI_HOST_FAILED;
            std::strcpy(value.message,message.c_str());
            *result=value;
        }
        return rc;
    } catch (...) { return KIKI_HOST_INTERNAL; }
}
