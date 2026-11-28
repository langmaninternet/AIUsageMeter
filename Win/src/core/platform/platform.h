#pragma once

// Interfaces for everything OS-dependent. Implementations: Win/src/platform/ (Windows), later Mac/.
// core/ only sees these interfaces and never includes OS headers.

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
    // Connection failure → ErrorCode::Network. Any HTTP status (including 4xx/5xx) → HttpResponse.
    virtual Result<HttpResponse> send(const HttpRequest& request) = 0;
};

enum class CredentialId {
    ClaudeOauth, // Win: <claude dir>/.credentials.json; Mac: Keychain "Claude Code-credentials"
    CodexAuth,   // <codex home>/auth.json
};

class ICredentialStore {
public:
    virtual ~ICredentialStore() = default;
    // Raw content (JSON). READ ONLY: never write, modify or copy a CLI's credentials.
    virtual Result<std::string> read(CredentialId id) = 0;
};

struct ProcessQuery {
    std::vector<std::string> exeNames;          // matched against the exe file name, case-insensitive
    std::vector<std::string> pathExcludes;      // skip when the exe path contains this
    std::vector<std::string> nodeCmdlineMarker; // node(.exe): count when its command line contains this
};

class IProcessScanner {
public:
    virtual ~IProcessScanner() = default;
    // Count processes matching each query, from a single process snapshot.
    virtual std::vector<int> count(std::span<const ProcessQuery> queries) = 0;
};

class IEnvironment {
public:
    virtual ~IEnvironment() = default;
    virtual std::filesystem::path homeDir() const = 0;
    virtual std::filesystem::path configDir() const = 0; // Win: %APPDATA%\AIUsageMeter
    virtual std::filesystem::path dataDir() const = 0;   // Win: %LOCALAPPDATA%\AIUsageMeter
    virtual std::string getEnv(const char* name) const = 0; // UTF-8, "" when unset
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

// Where the CLIs keep their data (same rules as the CLIs themselves).
std::filesystem::path claudeDir(const IEnvironment& env);        // $CLAUDE_CONFIG_DIR or ~/.claude
std::filesystem::path claudeConfigFile(const IEnvironment& env); // $CLAUDE_CONFIG_DIR/.claude.json or ~/.claude.json
std::filesystem::path codexHome(const IEnvironment& env);        // $CODEX_HOME or ~/.codex

} // namespace aum
