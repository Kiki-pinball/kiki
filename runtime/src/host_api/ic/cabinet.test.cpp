// Isolated device and scripted service. Never use the host user's IC files or the network.
#include <kiki_host_catalog.h>
#include "cabinet.hpp"
#include <cstring>
#include <iostream>
#ifdef KIKI_IC_GAME_FIXTURE
#include "ic_server/kiki_ic_service.h"
#endif
#include <stdexcept>

namespace kiki::ic {
static fs::path root;
fs::path fixtureDirectory() { return root; }
static std::string method, request, response, key, uploadResult;
std::string exchange(const std::string& token, const std::string& action, const std::string& body) {
    if (key.empty()) key=token;
    if (token.size()!=64 || token!=key) throw std::runtime_error("device identity changed");
    method=action;
    request=body;
    return action=="progress" ? uploadResult : response;
}
} // namespace kiki::ic

static void check(bool value) {
    if (!value) throw std::runtime_error("IC fixture failed");
}
#ifdef KIKI_IC_GAME_FIXTURE
static std::string game(const std::string& endpoint, const std::string& body, bool eligible) {
    auto path=(kiki::ic::root/"local_ic").u8string();
    std::filesystem::create_directories(std::filesystem::u8path(path));
    kiki_ic_service_config_t config{};
    config.struct_size=sizeof(config);
    config.local_ic_dir=path.c_str();
    config.game_id="DEMO_PREMIUM";
    config.game_version="1.0";
    config.record_scores=eligible;
    auto url="https://api.sternpinball.io/api/v3/game/"+endpoint;
    kiki_ic_service_request_t input{};
    input.struct_size=sizeof(input);
    input.method=body.empty() ? "GET" : "POST";
    input.url=url.c_str();
    input.body=body.c_str();
    kiki_ic_service_response_t output{};
    output.struct_size=sizeof(output);
    check(!kiki_ic_service_handle(&config,&input,&output));
    std::string result(output.body,output.body_length);
    const auto status=output.status;
    kiki_ic_service_response_release(&output);
    check(status==200);
    return result;
}
#endif

int main() {
    using namespace kiki::ic;
    root=fs::temp_directory_path()/("kiki-ic-"+randomHex(16));
    if (!fs::create_directory(root)) return 1;
    int rc=0;
    try {
        const std::string ticket="11111111-1111-4111-8111-111111111111";
        const std::string confirm="22222222-2222-4222-8222-222222222222";
        const std::string uuid="33333333-3333-4333-8333-333333333333";
        const std::string data="\tRoger\tROG\tFox\troger";
        kiki_host_ic_pair_state result{};
        check(kiki_host_ic_pair(KIKI_IC_BEGIN,nullptr,&result)==KIKI_HOST_INVALID && method.empty());
        result.abi=KIKI_HOST_ABI;
        result.size=sizeof(result);
        auto call=[&](uint32_t action, const std::string& id="") {
            return kiki_host_ic_pair(action,id.c_str(),&result);
        };
        check(call(KIKI_IC_PROFILE)==KIKI_HOST_NOT_FOUND && method.empty());
        response="code\t"+ticket+"\tK7PM\t120";
        check(!call(KIKI_IC_BEGIN) && result.state==KIKI_IC_CODE && result.ticket==ticket &&
              !std::strcmp(result.code,"K7PM") && method=="begin" && request=="approval");
        check(std::strstr(result.message,"Waiting for a match") && std::strstr(result.message,"120s"));
        response="pending\t"+confirm+data+"\t90";
        check(!call(KIKI_IC_CHECK,ticket) && request==ticket && result.state==KIKI_IC_PENDING &&
              result.ticket==confirm && !result.uuid[0] && linked().uuid.empty());
        check(std::strstr(result.message,"Code used") && std::strstr(result.message,"@roger"));
        check(call(KIKI_IC_ACCEPT,"bad")==KIKI_HOST_INVALID);
        response="linked\t"+uuid+data;
        check(!call(KIKI_IC_ACCEPT,confirm) && method=="accept" && request==confirm && result.uuid==uuid);
        method.clear();
        check(!call(KIKI_IC_PROFILE) && method.empty() && result.uuid==uuid && linked().username=="roger");
        response="expired";
        check(!call(KIKI_IC_CHECK,ticket) && result.state==KIKI_IC_CLOSED && linked().uuid==uuid);
        check(std::strstr(result.message,"expired"));
        response="cancelled";
        check(!call(KIKI_IC_CANCEL,ticket) && result.state==KIKI_IC_CLOSED && std::strstr(result.message,"cancelled"));
        response="limited";
        check(!call(KIKI_IC_BEGIN) && result.state==KIKI_IC_CLOSED && std::strstr(result.message,"limit"));
        response="linked\t"+ticket+data+std::string(100,'X');
        check(call(KIKI_IC_ACCEPT,confirm)!=KIKI_HOST_OK && linked().uuid==uuid);
        record(ticket,"demo","score","100");
        check(!fs::exists(root/"outbox"));
        record(uuid,"demo","score","12345");
        const auto file=fs::directory_iterator(root/"outbox")->path();
        check(read(file)==uuid+"\tdemo\tscore\t12345");
        Connection client;
        const auto run=randomHex(16);
        int scans=0;
        auto login=[&](const char* id){ check(id==uuid); ++scans; return true; };
        response="login\t"+ticket+data+"\t100\t3";
        client.tick(run,uuid,login);
        check(!scans && request==run+"\trejected\t100");
        response="login\t"+uuid+data+"\t101\t0";
        client.tick(run,uuid,login);
        check(scans==0);
        response="login\t"+uuid+data+"\t102\t4";
        client.tick(run,uuid,login);
        check(scans==1 && method=="ack" && request==run+"\tsent\t102");
        response="idle";
        client.tick(run,uuid,login);
        check(method=="progress" && request==read(file) && fs::exists(file));
        uploadResult="ok";
        client.tick(run,uuid,login);
        check(!fs::exists(file) && scans==1);
#ifdef KIKI_IC_GAME_FIXTURE
        const auto auth=game("player_auth?user_uuid="+uuid,"",true);
        check(auth.find("\"initials\":\"ROG\"")!=std::string::npos &&
              auth.find("\"display_name\":\"Roger\"")!=std::string::npos);
        const std::string score="{\"final\":[{\"abort\":false,\"leaderboard\":\"sys_standard\","
            "\"user_uuid\":\""+uuid+"\",\"score\":12345}]}";
        game("session_end",score,false);
        check(fs::is_empty(root/"outbox"));
        game("session_end",score,true);
        check(read(fs::directory_iterator(root/"outbox")->path())==uuid+"\tDEMO_PRE\tscore\t12345");
        client.tick(run,uuid,login);
        check(fs::is_empty(root/"outbox"));
        check(save(root/"local_ic"/"achievement_library"/"DEMO"/"achievements.json",
            R"({"schema_version":1,"game_id":"DEMO","achievements":[{"key":"BALL","objective":"OB_BALL","title":"Ball","description":"Start","category":"Basic","points":1}]})"));
        game("session_update","{\"user_uuid\":\""+uuid+"\",\"achievements\":["
             "{\"achievement_key\":\"BALL\",\"completed\":true}]}",true);
        check(!fs::is_empty(root/"outbox"));
        check(read(fs::directory_iterator(root/"outbox")->path())==uuid+"\tDEMO_PREMIUM\taward\tBALL");
#endif
        response="unlinked";
        client.tick(run,uuid,login);
        check(linked().uuid.empty());
        response="code\t"+ticket+"\tK7PM\t120";
        check(!call(KIKI_IC_CONNECT) && request=="direct");
        response="linked\t"+uuid+data+"\tBasement";
        check(!call(KIKI_IC_CHECK,ticket) && result.state==KIKI_IC_LINKED && scans==1);
        check(!call(KIKI_IC_PROFILE) && std::strstr(result.message,"Connected to Roger") &&
              std::strstr(result.message,"Basement") && linked().uuid==uuid);
        check(call(KIKI_IC_DISCONNECT,ticket)==KIKI_HOST_NOT_FOUND && linked().uuid==uuid);
        response="";
        check(call(KIKI_IC_DISCONNECT,uuid)==KIKI_HOST_IO_ERROR && linked().uuid==uuid);
        response="unlinked";
        check(!call(KIKI_IC_DISCONNECT,uuid) && method=="disconnect" && request==uuid &&
              result.state==KIKI_IC_CLOSED && linked().uuid.empty() && credential(false)==key);
        check(!Profile::parse(uuid+"\tName\tACE\t"+std::string(49152,'a')+"\tuser").uuid.empty());
        check(Profile::parse(uuid+"\tName\tACE\t"+std::string(49153,'a')+"\tuser").uuid.empty());
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        rc=1;
    }
    fs::remove_all(root);
    return rc;
}
