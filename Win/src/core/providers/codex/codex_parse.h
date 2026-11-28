#pragma once

// Pure parsers for Codex CLI data (no IO). Formats: docs/03-providers.md#codex-cli

#include "model/types.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aum::codex {

struct RateLimit {
    double usedPercent = 0;
    int windowMinutes = 0;
    std::optional<SysSeconds> resetsAt;
};

struct RateLimitEvent {
    SysSeconds timestamp{}; // when the numbers were read (session event time or request time)
    std::string planType;   // "plus", "pro"…
    std::vector<RateLimit> limits;
};

// One session JSONL line → token_count event with valid rate_limits (limit_id "codex", primary not null).
std::optional<RateLimitEvent> parseJsonlLine(std::string_view line);

// Answer of GET https://chatgpt.com/backend-api/wham/usage (what Codex's /status shows).
std::optional<RateLimitEvent> parseLiveUsage(std::string_view json, SysSeconds fetchedAt);

// ~/.codex/auth.json (ChatGPT login): access token + account id, only while the token (a JWT) is valid for more than
// a minute. nullopt for an API-key login, an expired token or anything unreadable. Codex renews it itself, never us.
struct Auth {
    std::string accessToken; // NEVER log or display
    std::string accountId;
};
std::optional<Auth> parseAuth(std::string_view json, SysSeconds now);

// Event → UsageWindows at `now`. A window whose resetsAt has passed counts as reset (0%).
std::vector<UsageWindow> toWindows(const RateLimitEvent& ev, SysSeconds now);

std::string planDisplayName(std::string_view planType);

} // namespace aum::codex
