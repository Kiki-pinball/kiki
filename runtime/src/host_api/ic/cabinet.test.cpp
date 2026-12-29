// Isolated device and scripted service. Never use the host user's IC files or the network.
#include <kiki_host_catalog.h>
#include "cabinet.hpp"
#include <cstring>
#include <iostream>
#ifdef KIKI_IC_GAME_FIXTURE
#include "ic_server/kiki_ic_service.h"
#include "players.hpp"
#endif
#include <stdexcept>

// Exercise the production eligibility lookup with two synthetic adapters.
int32_t KIKI_HOST_CALL kiki_host_profile_at(uint32_t index, kiki_host_profile *p) {
    static const char* ids[]={"demo","DEMO","DEMO_PREMIUM","LOCAL_GAME"};
    if (index>=4) return KIKI_HOST_END;
    p->system_id=index==3 ? "other" : "spike2";
    p->game_id=ids[index];
    return KIKI_HOST_OK;
}

namespace kiki::ic {
static fs::path root;
fs::path fixtureDirectory() { return root; }
static std::string method, request, response, key, uploadResult, loginResult;
std::string exchange(const std::string& token, const std::string& action, const std::string& body) {
    if (key.empty()) key=token;
    if (token.size()!=64 || token!=key) throw std::runtime_error("device identity changed");
    method=action;
    request=body;
    if (action=="sync-login") return loginResult;
    return action=="progress" ? uploadResult : response;
}
} // namespace kiki::ic

#define check(test) do { if (!(test)) throw std::runtime_error("IC fixture failed at line "+std::to_string(__LINE__)); } while(false)
#ifdef KIKI_IC_GAME_FIXTURE
static std::unique_ptr<kiki_ic_profile_cache_t, decltype(&kiki_ic_profile_cache_destroy)>
    cache(kiki_ic_profile_cache_create(), kiki_ic_profile_cache_destroy);
static bool localOnly=false;
static std::string game(const std::string& endpoint, const std::string& body, bool eligible,
                        int expected=200, const std::string& origin="https://api.sternpinball.io") {
    auto path=(kiki::ic::root/"local_ic").u8string();
    std::filesystem::create_directories(std::filesystem::u8path(path));
    kiki_ic_service_config_t config{};
    config.struct_size=sizeof(config);
    config.local_ic_dir=path.c_str();
    config.profile_cache=cache.get();
    config.game_id="DEMO_PREMIUM";
    config.game_version="1.0";
    config.record_scores=eligible;
    config.local_players_only=localOnly;
    auto url=origin+(endpoint.front()=='/' ? endpoint : "/api/v3/game/"+endpoint);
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
    check(status==expected);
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
        check(!call(KIKI_IC_MODE) && !result.seconds && method.empty());
#ifdef KIKI_IC_GAME_FIXTURE
        {
#ifdef _WIN32
            const auto shared=root/"Kiki"/"IC"/"shared";
#ifdef KIKI_IC_EXPECT_PUBLIC_ROSTER
            const auto edition=root/"Kiki";
#else
            const auto edition=root/"Kiki Private";
#endif
            check(windowsPlayerFile(shared)==edition/"KikiData"/"config"/"insider-connected-players.json");
#endif
            check(!call(KIKI_IC_PLAYERS) && !result.uuid[0] && !result.avatar[0]);
            check(save(root/"standalone"/"local_ic"/"player_profile.conf","player1_uuid="+ticket+"\n"));
            check(!call(KIKI_IC_PLAYERS,(root/"standalone").u8string()) && ticket==result.uuid && !result.avatar[0]);
            check(!call(KIKI_IC_ADD_PLAYER,"\t\tAce\tace"));
            const std::string first=result.uuid;
            check(identifier(first) && std::string(result.avatar)==first+"\tAce\tACE\n");
            check(!call(KIKI_IC_ADD_PLAYER,"\t\tBob\tB") && first==result.uuid);
            const std::string rows=result.avatar;
            const auto other=rows.substr(rows.find('\n')+1,36);
            check(identifier(other) && !call(KIKI_IC_DEFAULT_PLAYER,"\t"+other) && other==result.uuid);
            check(!call(KIKI_IC_EDIT_PLAYER,"\t"+first+"\tAce One\tONE"));
            char id[37]{},name[97]{};
            check(kiki_ic_service_resolve_player(nullptr,"local_ic",first.c_str(),id,sizeof(id),name,sizeof(name))==1);
            check(first==id && std::string(name)=="Ace One");
            check(kiki_ic_service_resolve_player(nullptr,"local_ic",nullptr,id,sizeof(id),name,sizeof(name))==1);
            check(other==id && std::string(name)=="Bob");
            check(call(KIKI_IC_EDIT_PLAYER,"\t"+first+"\tBad\tBAD!")!=0);
            check(!call(KIKI_IC_DELETE_PLAYER,"\t"+other) && first==result.uuid);
            check(!call(KIKI_IC_DELETE_PLAYER,"\t"+first) && !result.uuid[0] && method.empty());
            const auto roster=root/"insider-connected-players.json";
            check(save(roster,"broken"));
            check(call(KIKI_IC_ADD_PLAYER,"\t\tPlayer\tPLY")!=0 && read(roster)=="broken");
            fs::remove(roster);
        }
#endif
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
        const auto loginId=randomHex(16);
        record(ticket,loginId,"demo","score","100");
        record(uuid,"","demo","score","100");
        check(!fs::exists(root/"outbox"));
        record(uuid,loginId,"demo","score","12345");
        const auto file=fs::directory_iterator(root/"outbox")->path();
        check(read(file)==uuid+"\t"+loginId+"\tdemo\tscore\t12345");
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
        client.tick(run,uuid,login,true);
        check(method=="testing" && scans==1 && fs::exists(file));
        check(!call(KIKI_IC_USE_LOCAL) && !result.seconds);
        method.clear();
        client.tick(run,uuid,login);
        check(method.empty() && scans==1 && fs::exists(file));
        check(!call(KIKI_IC_CONNECT) && result.state==KIKI_IC_CLOSED && method.empty());
        check(!call(KIKI_IC_CHECK,ticket) && result.state==KIKI_IC_CLOSED && method.empty());
        check(!call(KIKI_IC_GUESTS) && result.state==KIKI_IC_CLOSED && method.empty());
        check(call(KIKI_IC_RESULTS,"synced")==KIKI_HOST_NOT_FOUND && method.empty());
        check(!call(KIKI_IC_USE_ONLINE) && result.seconds);
        response="idle";
        std::chrono::steady_clock::time_point nextBatch{};
        client.tick(run,uuid,login,false,{},&nextBatch);
        check(method=="sync-login" && request==run+"\t"+uuid+"\t"+loginId && fs::exists(file));
        loginResult="ok";
        client.tick(run,uuid,login,false,{},&nextBatch);
        check(method=="poll" && fs::exists(file));
        nextBatch={};
        client.tick(run,uuid,login,false,{},&nextBatch);
        check(method=="progress" && request==run+"\t"+read(file) && fs::exists(file));
        uploadResult="ok";
        client.tick(run,uuid,login);
        check(!fs::exists(file) && scans==1);
        // A later eligible session must neither send nor discard an old offline result.
        const auto held=root/"outbox"/(uuid+"-held.result");
        const auto event=uuid+"\t"+loginId+"\tLOCAL_GAME\taward\tBALL";
        check(save(held,event));
        record(uuid,loginId,"demo","score","42");
        client.tick(run,uuid,login);
        check(method=="progress" && request==run+"\t"+uuid+"\t"+loginId+"\tdemo\tscore\t42");
        client.tick(run,uuid,login);
        check(method=="poll" && read(held)==event);
        fs::remove(held);
#ifdef KIKI_IC_GAME_FIXTURE
        // Reproduce a Gadget launch with no locally created player. Even a
        // legacy save with the same UUID must not seed the server identity.
        const auto local=root/"local_ic";
        check(save(local/"player_store.conf","missing-roster.json"));
        const std::string legacy=R"({"properties":{"legacy":true}})";
        check(save(local/"player_auth_cache.json",legacy));
        check(save(local/"player_data"/(uuid+".json"),legacy));
        method.clear();
        for (const auto* origin : {"https://api.sternpinball.io","https://sternapi.sternpinball.com",
                                  "https://sternapi.sternpinball.io"})
            check(game("game_auth","",true,200,origin).find("\"registered\":true")!=std::string::npos);
        check(game("game_auth","",true,0,"https://api.sternpinball.io.invalid").empty());
        check(method.empty()); // The game namespace is served entirely in process.
        const std::string score="{\"final\":[{\"abort\":false,\"leaderboard\":\"sys_standard\","
            "\"user_uuid\":\""+uuid+"\",\"score\":12345}]}";
        game("session_end",score,true);
        check(fs::is_empty(root/"outbox"));
        game("player_auth?user_uuid="+uuid,"",true);
        game("session_end",score,true);
        check(fs::is_empty(root/"outbox")); // A cached identity is not a scan.
        check(kiki_ic_service_accept_scan(cache.get(),uuid.c_str()));
        const auto auth=game("player_auth?user_uuid="+uuid,"",true);
        check(auth.find("\"initials\":\"ROG\"")!=std::string::npos &&
              auth.find("\"display_name\":\"Roger\"")!=std::string::npos &&
              auth.find("legacy")==std::string::npos);
        game("session_end",score,false);
        check(fs::is_empty(root/"outbox"));
        game("player_auth?user_uuid="+uuid,"",true);
        game("session_end","{",true,500);
        check(fs::is_empty(root/"outbox"));
        game("session_end",score,true);
        const auto best=read(fs::directory_iterator(root/"outbox")->path());
        check(best.substr(0,37)==uuid+"\t" && best.substr(69)=="\tDEMO_PRE\tscore\t12345");
        client.tick(run,uuid,login);
        check(fs::is_empty(root/"outbox"));
        check(save(root/"local_ic"/"achievement_library"/"DEMO"/"achievements.json",
            R"({"schema_version":1,"game_id":"DEMO","achievements":[{"key":"BALL","objective":"OB_BALL","title":"Ball","description":"Start","category":"Basic","points":1,"image":{"file":"ball.png"}}]})"));
        const auto award="{\"user_uuid\":\""+uuid+"\",\"achievements\":["
             "{\"achievement_key\":\"BALL\",\"completed\":true}]}";
        // A game end does not expire a game-managed login.
        game("session_update",award,true);
        check(read(local/"player_data"/(uuid+".json"))==legacy);
        check(!fs::exists(local/"missing-roster.json"));
        check(!fs::is_empty(root/"outbox"));
        const auto earned=read(fs::directory_iterator(root/"outbox")->path());
        check(earned.substr(0,37)==uuid+"\t" && earned.substr(69)=="\tDEMO_PREMIUM\taward\tBALL");
        check(earned.substr(37,32)==best.substr(37,32));
        client.tick(run,uuid,login);
        const auto grant=randomHex(16);
        const std::string guest=ticket+"\tAlice\tALI\tFox\talice";
        response="guest\t"+grant+"\t"+guest+"\t103\t4";
        client.tick(run,uuid,[&](const char* id){return ticket==id;},false,
            [&](const char* owner,const char* data,const char* proof) {
                return kiki_ic_offer_guest(cache.get(),owner,data,proof)!=0;
            });
        check(request==run+"\tsent\t103" && linked().uuid==uuid);
        response="idle";
        check(kiki_ic_service_accept_scan(cache.get(),ticket.c_str()));
        check(!kiki_ic_service_accept_scan(cache.get(),ticket.c_str())); // Guest access is one scan per tap.
        check(game("player_auth?user_uuid="+ticket,"",true).find("Alice")!=std::string::npos);
        const auto session=std::string("{\"session_uuid\":\"")+confirm+"\",";
        const auto anon=std::string("00000000-0000-0000-0000-000000000000");
        game("session_update",session+"\"player_number\":1,\"ball_number\":1,\"user_uuid\":\""+anon+
            "\",\"score\":999,\"roster\":[{\"player\":2,\"user_uuid\":\""+ticket+"\"}]}",true);
        check(fs::is_empty(root/"outbox"));
        // An anonymous final with another player's UUID nested inside the
        // roster must not be treated as that player's score.
        game("session_end",session+"\"final\":[{\"abort\":false,\"leaderboard\":\"sys_standard\","
            "\"player_number\":3,\"score\":9876,\"roster\":[{\"user_uuid\":\""+ticket+"\"}]}]}",true);
        check(fs::is_empty(root/"outbox"));
        const std::string localId="44444444-4444-4444-8444-444444444444";
        auto row=[](const std::string& id,int slot,bool abort=false) {
            return "{\"user_uuid\":\""+id+"\",\"player_number\":"+std::to_string(slot)+
                ",\"score\":1000,\"total_balls_played\":3,\"leaderboard\":\"sys_standard\",\"abort\":"+
                (abort?"true":"false")+"}";
        };
        game("session_end",session+"\"achievements\":[{\"achievement_key\":\"BALL\",\"completed\":true}],"
             "\"final\":["+row(ticket,1)+","+row(uuid,2)+","+
             row(localId,3)+","+row(anon,4)+"]}",true);
        check(recent(ticket,true).find("\tfinal\t1000\t"+confirm+"\t1\t3\t")!=std::string::npos);
        check(!call(KIKI_IC_RESULTS,"paired") && std::strstr(result.avatar,"\t2\t3\t"));
        check(!call(KIKI_IC_RESULTS,localId) && std::strstr(result.avatar,"\t3\t3\t") &&
              std::strstr(result.avatar,"DEMO_PRE\tscore\t1000"));
        localStat(localId,"DEMO_PRE","score","300");
        localStat(localId,"DEMO_PRE","award","LOCAL_ONLY");
        check(!call(KIKI_IC_RESULTS,localId) && std::strstr(result.avatar,"DEMO_PRE\tscore\t1000") &&
              std::strstr(result.avatar,"LOCAL_ONLY") && !std::strstr(result.avatar,"\tscore\t300"));
        // Old per-game files can mix local scores and awards. Filter only
        // the ineligible awards, without rewriting the shared display index.
        localStat(localId,"LOCAL_GAME","award","OLD_BADGE");
        localStat(localId,"LOCAL_GAME","score","7654");
        const auto snapshot=recent(localId,false);
        check(snapshot.find("OLD_BADGE")!=std::string::npos);
        check(!call(KIKI_IC_RESULTS,localId) && !std::strstr(result.avatar,"OLD_BADGE") &&
              std::strstr(result.avatar,"LOCAL_GAME\tscore\t7654") && std::strstr(result.avatar,"LOCAL_ONLY"));
        check(recent(localId,false)==snapshot);
        check(!call(KIKI_IC_RESULTS,"paired") && !std::strstr(result.avatar,"LOCAL_ONLY"));
        response="records\nLOCAL_GAME\tscore\t1000\nDEMO\tscore\t7000\nDEMO\taward\tBALL\n";
        check(!call(KIKI_IC_RESULTS,"synced") && method=="records" && request==uuid &&
              std::strstr(result.avatar,"\taward\tBALL") && !std::strstr(result.avatar,"1000"));
        response="";
        check(!call(KIKI_IC_RESULTS,"synced") && std::strstr(result.message,"Offline") &&
              std::strstr(result.avatar,"\t2\t3\t"));
        response="idle";
        check(recent(localId,true).empty() && recent(anon,false).empty());
        int sent=0;
        for (int i=0;i<2;++i) {
            client.tick(run,uuid,login);
            check(method=="progress" && request.find(localId)==std::string::npos &&
                  request.find(anon)==std::string::npos);
            check(request.find("\tscore\t1000")!=std::string::npos && request.find("\tfinal\t")!=std::string::npos);
            sent |= request.find(grant)!=std::string::npos ? 1 : 2;
        }
        check(sent==3 && fs::is_empty(root/"outbox"));
        game("session_update",session+"\"player_number\":2,\"ball_number\":2,\"user_uuid\":\""+uuid+
            "\",\"score\":999}",true);
        check(fs::is_empty(root/"outbox")); // A delayed update cannot replace a final.
        // A player may be identified after scoring. An aborted game still has
        // a reported slot and score, but never qualifies as a personal best.
        const auto nextSession=std::string("{\"session_uuid\":\"")+localId+"\",";
        game("session_update",nextSession+"\"player_number\":4,\"ball_number\":2,\"user_uuid\":\""+anon+
            "\",\"score\":900}",true);
        check(fs::is_empty(root/"outbox"));
        game("session_update",nextSession+"\"player_number\":4,\"ball_number\":2,\"user_uuid\":\""+ticket+
            "\",\"score\":950,\"identity_changed\":true}",true);
        check(recent(ticket,true).find("\treported\t950\t"+localId+"\t4\t2\t")!=std::string::npos);
        game("session_end",nextSession+"\"final\":["+row(ticket,4,true)+"]}",true);
        check(recent(ticket,true).find("\taborted\t1000\t"+localId+"\t4\t3\t")!=std::string::npos);
        client.tick(run,uuid,login);
        check(method=="progress" && request.find(grant)!=std::string::npos && request.find("\tscore\t")==std::string::npos &&
              request.find("\taborted\t1000\t")!=std::string::npos && fs::is_empty(root/"outbox"));
        // The same game and catalogue under a score-only host policy. A
        // previously authenticated account must not enable awards or sync.
        const auto descriptors="game_achievement_descriptors";
        const auto image="/stern-assets/achievements/DEMO/ball.png";
        const auto loopback="http://127.0.0.1:8345";
        check(save(local/"achievement_library"/"DEMO"/"images"/"ball.png","\x89PNG\r\n\x1a\n"));
        check(game(descriptors,"",true).find("BALL")!=std::string::npos);
        check(!game(image,"",true,200,loopback).empty());
        localOnly=true;
        check(game(descriptors,"",true).find("\"achievement_descriptors\":[]")!=std::string::npos);
        game(image,"",true,404,loopback);
        check(save(local/"missing-roster.json","{\"schema\":1,\"active_player_id\":\"p\","
            "\"players\":[{\"id\":\"p\",\"display_name\":\"LocalPlayer\",\"user_uuid\":\""+localId+"\"}]}"));
        const auto playerFile=local/"player_data"/(localId+".json");
        const auto history=local/"history"/"DEMO"/(localId+".json");
        const auto properties="/api/v2/game/player_properties?user_uuid="+localId;
        const auto awards="/api/v2/game/player_achievements?user_uuid="+localId;
        const auto localAuth="player_auth?user_uuid="+localId;
        const std::string completion=R"("achievements":[{"achievement_key":"BALL","completed":true}])";
        const auto update="{\"user_uuid\":\""+localId+"\","+completion+"}";
        check(save(local/"achievement_history.conf","history"));
        check(save(history,"unavailable history")); // Must not block login or saves.
        check(save(local/"high_scores.conf","bests"));
        const auto cached="{\"properties\":{\"level\":3},"+completion+"}";
        check(save(local/"player_auth_cache.json",cached));
        const auto loginBody=game(localAuth,"",true);
        check(loginBody.find("LocalPlayer")!=std::string::npos && loginBody.find("\"level\":3")!=std::string::npos);
        check(loginBody.find("\"achievements\":[]")!=std::string::npos);
        check(read(playerFile).find("\"level\":3")!=std::string::npos && read(playerFile).find("BALL")==std::string::npos);
        check(read(local/"player_auth_cache.json")==cached);
        game("player_auth?user_uuid="+uuid,"",true,403);

        const std::string progress=R"([{"achievement_key":"BALL","completed":false}])";
        const auto oldState="{\"properties\":{\"level\":4},\"achievement_history_generation\":\"old\","
            "\"achievements\":"+progress+"}";
        check(save(playerFile,oldState));
        check(game(localAuth,"",true).find("BALL")==std::string::npos);
        check(game(awards,"",true).find("\"player_achievements\":[]")!=std::string::npos);
        check(read(local/"profile.json").find("BALL")==std::string::npos);
        const auto oldEvents=read(local/"events.jsonl");
        game("session_update",update,true);
        auto localFinal=row(localId,1);
        localFinal.replace(localFinal.find("1000"),4,"4321");
        localFinal.insert(1,R"("player_achievements":[{"achievement_key":"NESTED"}],)");
        game("session_end",nextSession+"\"user_uuid\":\""+localId+"\","+completion+
            ",\"final\":["+localFinal+","+row(uuid,2)+"]}",true);
        check(read(playerFile)==oldState);
        const auto reply=game(properties,"{\"properties\":{\"bonus\":7},"+completion+"}",true);
        check(reply.find("\"level\":4")!=std::string::npos && reply.find("\"bonus\":7")!=std::string::npos &&
              reply.find("\"achievements\":[]")!=std::string::npos);
        const auto stored=read(playerFile);
        check(stored.find(progress)!=std::string::npos && stored.find("\"old\"")!=std::string::npos &&
              stored.find("\"bonus\":7")!=std::string::npos);
        check(read(history)=="unavailable history");
        const auto events=read(local/"events.jsonl");
        check(events.compare(0,oldEvents.size(),oldEvents)==0);
        const auto added=events.substr(oldEvents.size());
        check(added.find("BALL")==std::string::npos && added.find("NESTED")==std::string::npos &&
              added.find("4321")!=std::string::npos);
        check(recent(localId,false).find("\taward\tBALL")==std::string::npos);
        check(recent(localId,false).find("\taward\tLOCAL_ONLY")!=std::string::npos);
        check(recent(localId,false).find("\tfinal\t4321\t"+localId+"\t1\t")!=std::string::npos);
        check(recent(localId,false).find("\tscore\t4321")!=std::string::npos);
        check(read(local/"bests"/"DEMO_PRE"/(localId+".json")).find("\"score\":4321")!=std::string::npos);
        check(fs::is_empty(root/"outbox"));

        // Returning to a normal table restores local awards and shared history.
        localOnly=false;
        check(fs::remove(history));
        game("session_update",update,true);
        check(recent(localId,false).find("\taward\tBALL")!=std::string::npos);
        check(read(history).find("BALL")!=std::string::npos);
        check(game(awards,"",true).find("BALL")!=std::string::npos);
        check(fs::is_empty(root/"outbox"));
        kiki_ic_profile_cache_flush(cache.get());
        game("session_end",score,true);
        check(fs::is_empty(root/"outbox"));
#endif
        check(save(root/"outbox"/"legacy.event",uuid+"\tDEMO_PRE\tscore\t999999"));
        client.tick(run,uuid,login);
        client.tick(run,uuid,login);
        check(method=="poll" && fs::exists(root/"outbox"/"legacy.event"));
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
