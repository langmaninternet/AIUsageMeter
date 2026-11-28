#include "platform/platform.h"

namespace aum {

namespace {

std::filesystem::path fromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

} // namespace

std::filesystem::path claudeDir(const IEnvironment& env) {
    auto dir = env.getEnv("CLAUDE_CONFIG_DIR");
    return dir.empty() ? env.homeDir() / ".claude" : fromUtf8(dir);
}

std::filesystem::path claudeConfigFile(const IEnvironment& env) {
    auto dir = env.getEnv("CLAUDE_CONFIG_DIR");
    return dir.empty() ? env.homeDir() / ".claude.json" : fromUtf8(dir) / ".claude.json";
}

std::filesystem::path codexHome(const IEnvironment& env) {
    auto dir = env.getEnv("CODEX_HOME");
    return dir.empty() ? env.homeDir() / ".codex" : fromUtf8(dir);
}

} // namespace aum
