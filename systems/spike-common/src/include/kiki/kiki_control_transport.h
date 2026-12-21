#pragma once
#include <cstdint>
#include <memory>
#include <string>
namespace kiki::control {
// Single-threaded bounded newline transport shared by machine/session adapters.
// Call open/poll/sendLine/close on one owner thread. No game, runtime, or UI dependency.
class LineServer {
public:
    LineServer();
    virtual ~LineServer();
    LineServer(const LineServer&) = delete;
    LineServer& operator=(const LineServer&) = delete;
    bool open(uint16_t port, const std::string& address);
    void poll(unsigned waitMilliseconds = 10);
    void close();
    bool connected() const;
    void sendLine(const std::string& message);
protected:
    virtual void onConnected() = 0;
    virtual void onDisconnected() = 0;
    virtual void onLine(const std::string& line) = 0;
    virtual void onLog(const std::string&) {}
private:
    struct State;
    std::unique_ptr<State> state;
    bool openListen();
    void closeListen();
    void closeClient();
    void acceptClient();
    void readClient();
    void flushWrites();
};
}
