#include "platform/win_platform.h"
#include "platform/win_util.h"

#include <windows.h>
#include <winhttp.h>

namespace aum::win {

namespace {

struct Handle {
    HINTERNET h = nullptr;
    explicit Handle(HINTERNET x) : h(x) {}
    ~Handle() {
        if (h) {
            WinHttpCloseHandle(h);
        }
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return h != nullptr; }
};

std::string lastErrorText(const char* what) {
    return std::string(what) + " failed (WinHTTP error " + std::to_string(GetLastError()) + ")";
}

} // namespace

WinHttpClient::WinHttpClient() {
    // AUTOMATIC_PROXY: use the system proxy (Win 8.1+). Windows handles TLS.
    m_session = WinHttpOpen(L"AIUsageMeter/0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
}

WinHttpClient::~WinHttpClient() {
    if (m_session) {
        WinHttpCloseHandle(static_cast<HINTERNET>(m_session));
    }
}

Result<HttpResponse> WinHttpClient::send(const HttpRequest& req) {
    if (!m_session) {
        return fail(ErrorCode::Network, lastErrorText("WinHttpOpen"));
    }
    std::wstring url = widen(req.url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    wchar_t extra[2048]{};
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        return fail(ErrorCode::Internal, "invalid URL");
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTPS) {
        return fail(ErrorCode::Internal, "only HTTPS is allowed");
    }

    const int timeoutMs = static_cast<int>(req.timeout.count() * 1000);
    WinHttpSetTimeouts(static_cast<HINTERNET>(m_session), timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    Handle conn(WinHttpConnect(static_cast<HINTERNET>(m_session), host, uc.nPort, 0));
    if (!conn) {
        return fail(ErrorCode::Network, lastErrorText("WinHttpConnect"));
    }
    std::wstring object = std::wstring(path) + extra;
    std::wstring method = widen(req.method);
    Handle request(WinHttpOpenRequest(conn.h, method.c_str(), object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) {
        return fail(ErrorCode::Network, lastErrorText("WinHttpOpenRequest"));
    }
    // Do not follow redirects to another host, so the token is never sent elsewhere.
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof redirect);
    DWORD noCookies = WINHTTP_DISABLE_COOKIES;
    WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &noCookies, sizeof noCookies);

    std::wstring headers;
    for (const auto& [k, v] : req.headers) {
        headers += widen(k) + L": " + widen(v) + L"\r\n";
    }
    BOOL ok = WinHttpSendRequest(request.h, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                                 headers.empty() ? 0 : static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    // Wipe the header copy (contains the token) from memory as soon as possible.
    SecureZeroMemory(headers.data(), headers.size() * sizeof(wchar_t));
    if (!ok) {
        return fail(ErrorCode::Network, lastErrorText("WinHttpSendRequest"));
    }
    if (!WinHttpReceiveResponse(request.h, nullptr)) {
        return fail(ErrorCode::Network, lastErrorText("WinHttpReceiveResponse"));
    }
    DWORD status = 0;
    DWORD size = sizeof status;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);

    HttpResponse resp;
    resp.status = static_cast<int>(status);
    constexpr std::size_t kMaxBody = 4u << 20;
    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail)) {
            return fail(ErrorCode::Network, lastErrorText("WinHttpQueryDataAvailable"));
        }
        if (avail == 0) {
            break;
        }
        std::size_t old = resp.body.size();
        if (old + avail > kMaxBody) {
            return fail(ErrorCode::Network, "response too large");
        }
        resp.body.resize(old + avail);
        DWORD read = 0;
        if (!WinHttpReadData(request.h, resp.body.data() + old, avail, &read)) {
            return fail(ErrorCode::Network, lastErrorText("WinHttpReadData"));
        }
        resp.body.resize(old + read);
    }
    return resp;
}

} // namespace aum::win
