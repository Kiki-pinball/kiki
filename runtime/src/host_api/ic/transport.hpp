// Private runtime transport. Never return the bearer token to either host.
#pragma once
#include "progress.hpp"
#ifdef _WIN32
#include <winhttp.h>
#else
#include <curl/curl.h>
#endif
namespace kiki::ic {
#ifdef _WIN32
inline std::string post(const std::string& token, const std::string& action, const std::string& payload) {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"Kiki IC/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 1500, 1500, 2000, 2000)) return {};
    Handle host(WinHttpConnect(session.get(), L"ic.kiki-pinball.com", INTERNET_DEFAULT_HTTPS_PORT, 0),
                WinHttpCloseHandle);
    if (!host) return {};
    const auto path = L"/api/cabinet/v2/" + std::wstring(action.begin(), action.end());
    Handle request(WinHttpOpenRequest(host.get(), L"POST", path.c_str(), nullptr, nullptr,
                                      nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    const auto header = L"Authorization: Bearer " + std::wstring(token.begin(), token.end());
    DWORD status = 0, size = sizeof status;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off) ||
        !WinHttpSendRequest(request.get(), header.c_str(), DWORD(-1), const_cast<char*>(payload.data()),
                            DWORD(payload.size()), DWORD(payload.size()), 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr) ||
        !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr) || status != 200) return {};
    std::string body;
    const size_t limit=action=="save-read" ? progress::snapshotLimit : 52000;
    while (body.size() <= limit) {
        char bytes[4096];
        DWORD count = 0;
        if (!WinHttpReadData(request.get(), bytes, sizeof bytes, &count)) return {};
        if (!count) return body;
        body.append(bytes, count);
    }
    return {};
}
#else
inline std::string post(const std::string& token, const std::string& action, const std::string& payload) {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> request(curl_easy_init(), curl_easy_cleanup);
    const auto url = "https://ic.kiki-pinball.com/api/cabinet/v2/" + action;
    const auto auth = "Authorization: Bearer " + token;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr, auth.c_str()), curl_slist_free_all);
    auto* handle = request.get();
    std::string body;
    struct Download { std::string& text; size_t limit; };
    Download download{body,action=="save-read" ? progress::snapshotLimit : 52000};
    auto receive = +[](char* data, size_t size, size_t count, void* context) -> size_t {
        auto& sink = *static_cast<Download*>(context);
        auto& text = sink.text;
        if (size != 1 || count > sink.limit - text.size()) return 0;
        try { text.append(data, count); } catch (...) { return 0; }
        return count;
    };
    long status = 0;
    if (!handle || !headers ||
        curl_easy_setopt(handle, CURLOPT_URL, url.c_str()) ||
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L) ||
        curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L) ||
        curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, 4000L) ||
        curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers.get()) ||
        curl_easy_setopt(handle, CURLOPT_POSTFIELDS, payload.c_str()) ||
        curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, receive) ||
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &download) ||
        curl_easy_perform(handle) || curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status) ||
        status != 200) return {};
    return body;
}
#endif
} // namespace kiki::ic
