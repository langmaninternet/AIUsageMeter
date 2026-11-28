#pragma once

// Pure parsers for Claude Code data (no IO), tested with fixtures.
// Formats: docs/03-providers.md#claude-code

#include "model/types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aum::claude {

struct Credentials {
    std::string accessToken; // NEVER log or display
    std::optional<SysSeconds> expiresAt;
    std::string subscriptionType;
    std::string rateLimitTier;
};

Result<Credentials> parseCredentials(std::string_view json);

// Usable for a request: present and valid for more than a minute (Claude Code renews it itself, we never do).
bool tokenUsable(const Credentials& c, SysSeconds now);

// From .credentials.json: "max" + "default_claude_max_5x" → "Max 5x"; "pro" → "Pro"; "team" → "Team".
std::string planDisplayName(std::string_view subscriptionType, std::string_view rateLimitTier);

// Response of GET /api/oauth/usage → official windows (five_hour, seven_day, seven_day_opus, seven_day_sonnet).
Result<std::vector<UsageWindow>> parseUsageResponse(std::string_view json);

// ~/.claude.json, written by Claude Code itself.
struct ClaudeConfig {
    std::vector<UsageWindow> cachedWindows;     // cachedUsageUtilization.utilization (same shape as the endpoint)
    std::optional<SysSeconds> cachedAt;         // cachedUsageUtilization.fetchedAtMs
    std::string plan;                           // from oauthAccount: "Team Standard", "Max 20x", "Pro"…
};
std::optional<ClaudeConfig> parseClaudeConfig(std::string_view json);

// oauthAccount fields → plan name. organizationType "claude_team" + seatTier "team_standard" → "Team Standard";
// "claude_max" + userRateLimitTier "default_claude_max_20x" → "Max 20x".
std::string planFromAccount(std::string_view organizationType, std::string_view seatTier, std::string_view userTier);

struct AssistantEvent {
    SysSeconds timestamp{};
    std::string messageId;
    std::int64_t tokens = 0; // input + output + cache_creation + cache_read
};

// One JSONL line → assistant event (nullopt when not an assistant message or malformed).
std::optional<AssistantEvent> parseJsonlLine(std::string_view line);

struct LocalEstimate {
    std::optional<SysSeconds> windowStart;
    std::optional<SysSeconds> windowEnd;
    std::int64_t tokens = 0;
    int messages = 0;
    std::optional<SysSeconds> lastActivity;
};

// Rebuild the window active at `now` from events (any order; deduplicated by messageId).
// roundingMinutes > 0: floor the window start to that multiple (calibration, see docs/04-scheduler.md).
LocalEstimate estimateSessionWindow(std::vector<AssistantEvent> events, SysSeconds now, int windowMinutes = 300,
                                    int roundingMinutes = 0);

} // namespace aum::claude
