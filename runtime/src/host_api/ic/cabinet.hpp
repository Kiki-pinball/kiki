#pragma once
#include "progress.hpp"
#include <thread>
#include <atomic>
#include <functional>
#include <chrono>

namespace kiki::ic {
// The outbox is shared across games and may contain results from older clients.
bool remoteGame(const std::string& game);
bool standardGame(const std::string& game);
std::string credential(bool create);
std::string exchange(const std::string& token, const std::string& action, const std::string& body);

// Disconnect only the cached association. Keep the device key and game data.
inline bool forgetConnection(const std::string& uuid) {
    if (uuid.empty() || linked().uuid != uuid) return true;
    std::error_code ec;
    fs::remove(directory() / "profile", ec);
    if (ec) return false;
    fs::remove(directory() / "cabinet.name", ec);
    return true;
}

// One worker per running game. The service hands a request to just one run.
// Stop and join before the game stops. Never replay a scan after a network error.
class Connection {
    std::atomic<bool> stopping{false};
    std::thread worker;
    std::string game, loadedOwner;
    std::chrono::steady_clock::time_point retryAfter{};

    bool active(const std::string& owner) const {
        return !stopping.load() && online() && linked().uuid==owner;
    }
    enum class SaveRead { unavailable, loaded, stale };
    SaveRead loadSaves(const std::string& token,const std::string& run,const std::string& owner,
                   const std::string& player,const std::string& grant) {
        if (!progress::model(game) || !remoteGame(game) || !identifier(player) ||
            !active(owner) || (grant.empty() && owner!=player)) return SaveRead::unavailable;
        const auto body=exchange(token,"save-read",run+"\t"+player+"\t"+(grant.empty()?"-":grant)+"\t"+game);
        if (!active(owner)) return SaveRead::unavailable;
        const auto path=progress::snapshotFile(owner,player,game);
        if (body=="invalid" && !standardGame(game)) {
            // A denied read must not reactivate an earlier download on login.
            // Retain the bytes separately. Local saves and pending edits stay put.
            std::error_code ec;
            auto held=path;
            held.replace_extension(".held");
            fs::rename(path,held,ec);
            if (ec && ec!=std::errc::no_such_file_or_directory) return SaveRead::stale;
            return SaveRead::unavailable;
        }
        progress::Snapshot entries;
        return progress::decode(body,player,game,entries) && save(path,body)
            ? SaveRead::loaded : SaveRead::unavailable;
    }

    // Send one committed change at a time. Causal order matters even after a
    // lost acknowledgement. Never rewrite a stale edit onto a fresh base.
    void sendSave(const std::string& token,const std::string& run,const std::string& owner) {
        const auto changes=progress::pending(owner);
        for (const auto& [id,c]:changes) {
            if (changes.count(c.base) || !remoteGame(c.game)) continue;
            if (!active(owner)) return;
            const auto proof=run+"\t"+c.player+"\t"+c.login;
            auto status=exchange(token,"sync-login",proof);
            if (!active(owner)) return;
            if (status=="ok") status=exchange(token,"save-write",run+"\t"+c.message());
            if (!active(owner)) return;
            std::error_code ec;
            const auto file=progress::pendingFile(owner,id);
            if (status=="saved") {
                const auto path=progress::snapshotFile(owner,c.player,c.game);
                const auto previous=read(path,progress::snapshotLimit);
                progress::Snapshot snapshot;
                if (!previous.empty() && !progress::decode(previous,c.player,c.game,snapshot)) return;
                snapshot[c.key]={id,c.data};
                if (save(path,progress::encode(snapshot,c.player,c.game))) fs::remove(file,ec);
            } else if (status=="invalid" || status=="conflict" || status=="full") {
                auto held=file;
                held.replace_extension(status=="conflict"?".conflict":".rejected");
                fs::rename(file,held,ec); // Retain the complete local edit.
            }
            return;
        }
    }
public:
    Connection()=default;
    explicit Connection(const std::string& model) : game(model) {}
    ~Connection() { stop(); }
    void stop() noexcept {
        stopping.store(true);
        if (worker.joinable()) worker.join();
    }
    using Guest = std::function<bool(const char*,const char*,const char*)>;
    template<class Scan> void start(bool testing, Scan scan, Guest guest, const char* model=nullptr) noexcept {
        if (worker.joinable()) return;
        stopping.store(false);
        try {
            game=model ? model : "";
            loadedOwner.clear();
            retryAfter={};
            worker = std::thread([this,testing,scan,guest] {
                try {
                    const auto run = randomHex(16);
                    if (run.empty()) return;
                    std::chrono::steady_clock::time_point nextBatch{};
                    while (!stopping.load()) {
                        const auto player = linked();
                        try {
                            if (!player.uuid.empty() && online()) tick(run, player.uuid, scan, testing, guest, &nextBatch);
                        } catch (...) {} // A transient filesystem or network error should not stop polling.
                        for (int i = 0; i < 20 && !stopping.load(); ++i)
                            std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                } catch (...) {} // Local play remains available.
            });
        } catch (...) {}
    }
    // A single poll cycle is also exercised synchronously by the fixture.
    template<class Scan> void tick(const std::string& run, const std::string& uuid, Scan scan, bool testing=false, const Guest& guest={},
                                  std::chrono::steady_clock::time_point* nextBatch=nullptr) {
        if (!online() || linked().uuid!=uuid) return;
        const auto token = credential(false);
        if (token.empty()) return;
        const auto before = std::chrono::steady_clock::now();
        // Testing reports presence only. Never deliver a scan or sync progress.
        auto response = exchange(token, testing ? "testing" : "poll", run);
        if (stopping.load()) return;
        if (response == "unlinked") {
            loadedOwner.clear();
            forgetConnection(uuid);
            return;
        }
        if (testing || !online()) return;
        std::string grant;
        if (response.compare(0,6,"guest\t")==0) {
            if (!guest || response.size()<40 || response[38]!='\t') return;
            grant=response.substr(6,32);
            if (!token32(grant)) return;
            response="login\t"+response.substr(39);
        }
        if (response.compare(0, 6, "login\t") == 0) {
            const auto deadline = response.rfind('\t');
            if (deadline <= 6 || deadline + 2 != response.size() ||
                response.back() < '1' || response.back() > '4') return;
            const auto requestAt = response.rfind('\t', deadline - 1);
            if (requestAt <= 6 || requestAt == std::string::npos) return;
            const auto request = response.substr(requestAt + 1, deadline - requestAt - 1);
            if (request.empty() || request.find_first_not_of("0123456789") != std::string::npos) return;
            const auto ttl = std::chrono::seconds(response.back() - '0');
            const auto data = response.substr(6,requestAt - 6);
            const auto player = Profile::parse(data);
            // Guests can only be prefetched with a live, per-run grant.
            auto saves=SaveRead::unavailable;
            if (!player.uuid.empty() && (!grant.empty() || loadedOwner!=uuid) &&
                std::chrono::steady_clock::now()-before<ttl) {
                saves=loadSaves(token,run,uuid,player.uuid,grant);
                if (saves==SaveRead::loaded && grant.empty()) loadedOwner=uuid;
            }
            const bool accepted = saves!=SaveRead::stale && !player.uuid.empty() && active(uuid) &&
                std::chrono::steady_clock::now() - before < ttl && !stopping.load() &&
                (grant.empty() ? player.uuid==uuid : guest(uuid.c_str(),data.c_str(),grant.c_str())) &&
                scan(player.uuid.c_str());
            if (!online() || linked().uuid!=uuid || stopping.load()) return;
            exchange(token, "ack", run + (accepted ? "\tsent\t" : "\trejected\t") + request);
            if (accepted && grant.empty() && linked().uuid == uuid) save(directory() / "profile", data);
            return;
        }
        if (response != "idle" || !active(uuid)) return;
        // Fetch on the network worker, never in the emulated game. The
        // handler activates a snapshot only on a matching in-game login.
        if (!game.empty() && loadedOwner!=uuid && before>=retryAfter) {
            retryAfter=before+std::chrono::seconds(15);
            if (loadSaves(token,run,uuid,uuid,{})==SaveRead::loaded) loadedOwner=uuid;
        }
        sendSave(token,run,uuid);
        if ((nextBatch && before < *nextBatch) || !active(uuid)) return;
        std::error_code ec;
        // One bounded batch per idle poll. No mixed identities, no blocking
        // the emulation thread, and no replay of a website scan on retry.
        std::vector<std::pair<fs::path,std::string>> files;
        std::string player, login, model, batch;
        for (const auto& file : fs::directory_iterator(directory() / "outbox", ec)) {
            if (stopping.load()) return;
            if (file.path().extension()!=".result" ||
                file.path().filename().string().compare(0,37,uuid+"-")!=0) continue;
            const auto event=read(file.path(),1024);
            const auto fields=split(event,10);
            const bool datedAward=fields.size()==6 && fields[3]=="award" && !fields[5].empty() &&
                fields[5].size()<=10 && fields[5].find_first_not_of("0123456789")==std::string::npos;
            if ((fields.size()!=5 && !datedAward && fields.size()!=9) || !identifier(fields[0]) ||
                !token32(fields[1]) || !remoteGame(fields[2]) || event.find_first_of("\r\n")!=std::string::npos) continue;
            // Keep standard results together, including legacy model aliases.
            // Separately authorized games must not invalidate their neighbours.
            if (files.empty()) { player=fields[0]; login=fields[1]; model=fields[2]; }
            if (player!=fields[0] || login!=fields[1]) continue;
            if (model!=fields[2] && !(standardGame(model) && standardGame(fields[2]))) continue;
            if (!batch.empty()) batch+='\n';
            batch+=run+"\t"+event;
            files.emplace_back(file.path(),event);
            if (files.size()==16 || batch.size()>6800) break;
        }
        if (files.empty() || stopping.load() || !online() || linked().uuid!=uuid) return;
        // A short poll keeps taps responsive. Result uploads run separately,
        // at most one batch every 15 seconds across all players.
        if (nextBatch) *nextBatch = before + std::chrono::seconds(15);
        const auto receipt=exchange(token,"sync-login",run+"\t"+player+"\t"+login);
        if (!active(uuid)) return;
        if (receipt!="ok" && receipt!="invalid") return;
        const auto status=receipt=="ok" ? exchange(token,"progress",batch) : receipt;
        if (status=="ok") {
            for (const auto& entry:files) fs::remove(entry.first,ec);
        } else if (status=="invalid") {
            // Isolate bad records rather than discard a valid neighbour.
            for (const auto& [file,event]:files) {
                if (!active(uuid)) return;
                const auto single=files.size()==1 || receipt!="ok" ? status :
                    exchange(token,"progress",run+"\t"+event);
                if (single=="ok") fs::remove(file,ec);
                else if (single=="invalid") {
                    auto rejected=file;
                    rejected.replace_extension(".rejected");
                    fs::rename(file,rejected,ec);
                }
            }
        }
    }
};
} // namespace kiki::ic
