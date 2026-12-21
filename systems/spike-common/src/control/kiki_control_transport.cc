#include <kiki/kiki_control_transport.h>
#include <kiki/kiki_control_protocol.h>
#include <climits>
#include <cstring>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#define KIKI_SEND_FLAGS 0
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int SOCKET_ERROR = -1;
static int closesocket(int fd) { return close(fd); }
#if defined(MSG_NOSIGNAL)
#define KIKI_SEND_FLAGS MSG_NOSIGNAL
#else
#define KIKI_SEND_FLAGS 0
#endif
#endif


namespace kiki::control {
using namespace kiki::proto;
constexpr size_t kMaxPendingWriteBytes = static_cast<size_t>(kMaxLineBytes)*2u;
bool setNonblocking(SOCKET socket) {
#ifdef _WIN32
	u_long enabled = 1;
	return ioctlsocket(socket, FIONBIO, &enabled) == 0;
#else
	const int flags = fcntl(socket, F_GETFL, 0);
	return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

bool socketWouldBlock() {
#ifdef _WIN32
	return WSAGetLastError() == WSAEWOULDBLOCK;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

struct LineServer::State {
    uint16_t port = 0;
    std::string bindAddress;
    SOCKET listenFd = INVALID_SOCKET, clientFd = INVALID_SOCKET;
    std::string readBuffer, writeBuffer;
    size_t writeOffset = 0;
    bool socketsReady = false;
};
LineServer::LineServer() : state(new State) {}
LineServer::~LineServer() {
    // The owner closes while its callbacks still exist. Destruction is also safe on partial start.
    if (state->clientFd != INVALID_SOCKET) closesocket(state->clientFd);
    closeListen();
#ifdef _WIN32
    if (state->socketsReady) WSACleanup();
#endif
}
bool LineServer::open(uint16_t port, const std::string& address) {
    if (state->listenFd != INVALID_SOCKET || !port) return false;
#ifdef _WIN32
    if (!state->socketsReady) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2,2), &wsa)) return false;
        state->socketsReady = true;
    }
#endif
    state->port = port; state->bindAddress = address;
    return openListen();
}
void LineServer::close() { closeClient(); closeListen(); }
bool LineServer::connected() const { return state->clientFd != INVALID_SOCKET; }
void LineServer::sendLine(const std::string &message) {
	if (state->clientFd == INVALID_SOCKET) return;
	std::string framed = message;
	framed.push_back('\n');
	if (state->writeOffset) {
		state->writeBuffer.erase(0, state->writeOffset);
		state->writeOffset = 0;
	}
	if (framed.size() > kMaxPendingWriteBytes - state->writeBuffer.size()) {
		onLog("[kiki-control] client write queue overflow\n");
		closeClient();
		return;
	}
	state->writeBuffer += framed;
	flushWrites();
}

void LineServer::flushWrites() {
	while (state->clientFd != INVALID_SOCKET && state->writeOffset < state->writeBuffer.size()) {
		const size_t left = state->writeBuffer.size() - state->writeOffset;
		const int chunk = left > static_cast<size_t>(INT_MAX)
			? INT_MAX : static_cast<int>(left);
		const int n = static_cast<int>(send(
			state->clientFd, state->writeBuffer.data() + state->writeOffset, chunk,
			KIKI_SEND_FLAGS));
		if (n == SOCKET_ERROR && socketWouldBlock()) return;
		if (n <= 0 || n == SOCKET_ERROR) {
			closeClient();
			return;
		}
		state->writeOffset += static_cast<size_t>(n);
	}
	if (state->writeOffset == state->writeBuffer.size()) {
		state->writeBuffer.clear();
		state->writeOffset = 0;
	}
}

void LineServer::acceptClient() {
	sockaddr_in address;
	socklen_t length = sizeof(address);
	const SOCKET incoming =
		accept(state->listenFd, reinterpret_cast<sockaddr *>(&address), &length);
	if (incoming == INVALID_SOCKET) return;
#if defined(SO_NOSIGPIPE)
	int on = 1;
	setsockopt(incoming, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
	/* Outbound FPS and state traffic must never make runtime teardown wait on
	 * an attachment that stopped reading. A backpressured local client is
	 * disconnected and can resynchronize from a later snapshot. */
	if (!setNonblocking(incoming)) {
		closesocket(incoming);
		return;
	}
	if (state->clientFd != INVALID_SOCKET) {
		const std::string bye = std::string("{\"") + kType + "\":\"" + kBye +
			"\",\"" + kReason + "\":\"another control client is "
			"already connected\"}\n";
		send(incoming, bye.data(), static_cast<int>(bye.size()), KIKI_SEND_FLAGS);
		closesocket(incoming);
		return;
	}
	state->clientFd = incoming;
	onLog("[kiki-control] client connected\n");
	state->readBuffer.clear();
	onConnected();
}

void LineServer::readClient() {
	char buffer[4096];
	const int n = static_cast<int>(recv(state->clientFd, buffer, sizeof(buffer), 0));
	if (n == SOCKET_ERROR && socketWouldBlock()) return;
	if (n <= 0) {
		closeClient();
		return;
	}
	state->readBuffer.append(buffer, static_cast<size_t>(n));
	for (;;) {
		const size_t newline = state->readBuffer.find('\n');
		if (newline == std::string::npos) break;
		if (newline > static_cast<size_t>(kMaxLineBytes)) {
			onLog("[kiki-control] oversized control frame\n");
			closeClient();
			return;
		}
		std::string line = state->readBuffer.substr(0, newline);
		state->readBuffer.erase(0, newline + 1);
		if (line.empty()) continue;
		onLine(line);
		if (state->clientFd == INVALID_SOCKET) break;
	}
	if (state->readBuffer.size() > static_cast<size_t>(kMaxLineBytes)) {
		onLog("[kiki-control] oversized control frame\n");
		closeClient();
	}
}

bool LineServer::openListen() {
	state->listenFd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (state->listenFd == INVALID_SOCKET) {
		onLog("[kiki-control] failed to create socket for port " + std::to_string(state->port) + "\n");
		return false;
	}
	int reuse = 1;
	setsockopt(state->listenFd, SOL_SOCKET, SO_REUSEADDR,
		reinterpret_cast<const char *>(&reuse), sizeof(reuse));
	sockaddr_in address;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(state->port);
	if (inet_pton(AF_INET, state->bindAddress.c_str(), &address.sin_addr) != 1) {
		onLog("[kiki-control] invalid bind address " + state->bindAddress + "\n");
		closesocket(state->listenFd);
		state->listenFd = INVALID_SOCKET;
		return false;
	}
	if (bind(state->listenFd, reinterpret_cast<sockaddr *>(&address),
		    sizeof(address)) == SOCKET_ERROR ||
	    listen(state->listenFd, 1) == SOCKET_ERROR) {
		onLog("[kiki-control] failed to bind " + state->bindAddress + ":" + std::to_string(state->port) + "\n");
		closesocket(state->listenFd);
		state->listenFd = INVALID_SOCKET;
		return false;
	}
	onLog("[kiki-control] listening on " + state->bindAddress + ":" + std::to_string(state->port) + "\n");
	return true;
}

void LineServer::closeListen() {
	if (state->listenFd != INVALID_SOCKET) {
		closesocket(state->listenFd);
		state->listenFd = INVALID_SOCKET;
	}
}

void LineServer::closeClient() {
	if (state->clientFd != INVALID_SOCKET) {
		onDisconnected();
		closesocket(state->clientFd);
		state->clientFd = INVALID_SOCKET;
		onLog("[kiki-control] client disconnected\n");
	}
	state->readBuffer.clear();
	state->writeBuffer.clear();
	state->writeOffset = 0;
}

void LineServer::poll(unsigned waitMilliseconds) {
	if (state->listenFd == INVALID_SOCKET) return;
		fd_set readable;
		fd_set writable;
		FD_ZERO(&readable);
		FD_ZERO(&writable);
		FD_SET(state->listenFd, &readable);
		SOCKET maxFd = state->listenFd;
		if (state->clientFd != INVALID_SOCKET) {
			FD_SET(state->clientFd, &readable);
			if (state->writeOffset < state->writeBuffer.size())
				FD_SET(state->clientFd, &writable);
			if (state->clientFd > maxFd) maxFd = state->clientFd;
		}
		timeval timeout;
		timeout.tv_sec = 0;
		timeout.tv_usec = (waitMilliseconds > 100 ? 100 : waitMilliseconds) * 1000;
		const int ready = select(static_cast<int>(maxFd) + 1, &readable,
			&writable, nullptr, &timeout);
		if (ready > 0) {
			if (FD_ISSET(state->listenFd, &readable)) acceptClient();
			if (state->clientFd != INVALID_SOCKET && FD_ISSET(state->clientFd, &readable))
				readClient();
			if (state->clientFd != INVALID_SOCKET && FD_ISSET(state->clientFd, &writable))
				flushWrites();
		}
}

}
