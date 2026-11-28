#pragma once

// Interface cho mọi thứ phụ thuộc hệ điều hành. Hiện thực: Win/src/platform/ (Windows), sau này Mac/.
// core/ chỉ thấy các interface này, không include header của OS.

#include "model/error.h"

#include <chrono>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace aum {

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::chrono::seconds timeout{15};
};

struct HttpResponse {
    int status = 0;
    std::string body;
};

class IHttpClient {
public:
    virtual ~IHttpClient() = default;
    // Lỗi kết nối → ErrorCode::Network. HTTP status bất kỳ (kể cả 4xx/5xx) → trả về HttpResponse.
    virtual Result<HttpResponse> send(const HttpRequest& request) = 0;
};

enum class CredentialId {
    ClaudeOauth, // Win: ~/.claude/.credentials.json; Mac: Keychain "Claude Code-credentials"
};

class ICredentialStore {
public:
    virtual ~ICredentialStore() = default;
    // Trả nội dung thô (JSON). CHỈ ĐỌC: không bao giờ ghi/sửa/copy credential của CLI.
    virtual Result<std::string> read(CredentialId id) = 0;
};

struct ProcessQuery {
    std::vector<std::string> exeNames;          // so khớp tên file exe, không phân biệt hoa thường
    std::vector<std::string> pathExcludes;      // bỏ qua nếu đường dẫn exe chứa chuỗi này
    std::vector<std::string> nodeCmdlineMarker; // với node(.exe): đếm nếu command line chứa chuỗi này
};

class IProcessScanner {
public:
    virtual ~IProcessScanner() = default;
    // Đếm số process khớp với từng query, chỉ chụp danh sách process một lần.
    virtual std::vector<int> count(std::span<const ProcessQuery> queries) = 0;
};

class IEnvironment {
public:
    virtual ~IEnvironment() = default;
    virtual std::filesystem::path homeDir() const = 0;
    virtual std::filesystem::path configDir() const = 0; // Win: %APPDATA%\AIUsageMeter
    virtual std::filesystem::path dataDir() const = 0;   // Win: %LOCALAPPDATA%\AIUsageMeter
    virtual std::string getEnv(const char* name) const = 0;
};

class IClock {
public:
    virtual ~IClock() = default;
    virtual std::chrono::sys_seconds now() const = 0;
};

class SystemClock final : public IClock {
public:
    std::chrono::sys_seconds now() const override {
        return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
    }
};

} // namespace aum
