#pragma once

// Hàm parse thuần cho Codex CLI (không IO). Định dạng: docs/03-providers.md#codex-cli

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
    SysSeconds timestamp{};
    std::string planType; // "plus", "pro"…
    std::vector<RateLimit> limits;
};

// Một dòng JSONL → event token_count có rate_limits hợp lệ (limit_id "codex", primary khác null).
std::optional<RateLimitEvent> parseJsonlLine(std::string_view line);

// Event → các UsageWindow tại thời điểm `now`. Window có resetsAt đã qua được coi là đã reset (0%).
std::vector<UsageWindow> toWindows(const RateLimitEvent& ev, SysSeconds now);

std::string planDisplayName(std::string_view planType);

} // namespace aum::codex
