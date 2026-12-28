#pragma once
#include "store.hpp"
#include <thread>
#include <atomic>
#include <functional>
#include <chrono>

namespace kiki::ic {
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
public:
    ~Connection() { stop(); }
    void stop() noexcept {
        stopping.store(true);
        if (worker.joinable()) worker.join();
    }
    template<class Scan> void start(Scan scan) noexcept {
        if (worker.joinable()) return;
        stopping.store(false);
        try {
            worker = std::thread([this,scan] {
                try {
                    const auto run = randomHex(16);
                    if (run.empty()) return;
                    while (!stopping.load()) {
                        const auto player = linked();
                        if (!player.uuid.empty()) tick(run, player.uuid, scan);
                        for (int i = 0; i < 20 && !stopping.load(); ++i)
                            std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                } catch (...) {} // Local play remains available.
            });
        } catch (...) {}
    }
    // A single poll cycle is also exercised synchronously by the fixture.
    template<class Scan> void tick(const std::string& run, const std::string& uuid, Scan scan) {
        const auto token = credential(false);
        if (token.empty()) return;
        const auto before = std::chrono::steady_clock::now();
        auto response = exchange(token, "poll", run);
        if (stopping.load()) return;
        if (response == "unlinked") {
            forgetConnection(uuid);
            return;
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
            bool accepted = player.uuid == uuid && linked().uuid == uuid &&
                std::chrono::steady_clock::now() - before < ttl &&
                !stopping.load() && scan(uuid.c_str());
            exchange(token, "ack", run + (accepted ? "\tsent\t" : "\trejected\t") + request);
            if (accepted && linked().uuid == uuid) save(directory() / "profile", data);
            return;
        }
        if (response != "idle") return;
        std::error_code ec;
        for (const auto& file : fs::directory_iterator(directory() / "outbox", ec)) {
            if (stopping.load()) return;
            if (file.path().extension() != ".event") continue;
            const auto event = read(file.path(), 1024);
            if (event.compare(0,37,uuid + "\t") != 0) continue;
            const auto status = exchange(token,"progress",event);
            if (status == "ok") fs::remove(file.path(), ec);
            else if (status == "invalid") {
                // One malformed item should not block later progress.
                auto rejected=file.path();
                rejected.replace_extension(".rejected");
                fs::rename(file.path(),rejected,ec);
            }
            break;
        }
    }
};
} // namespace kiki::ic
