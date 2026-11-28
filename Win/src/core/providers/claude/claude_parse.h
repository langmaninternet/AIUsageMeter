#pragma once

// Hàm parse thuần cho Claude Code (không IO), để test bằng fixture.
// Định dạng: docs/03-providers.md#claude-code

#include "model/types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aum::claude {

struct Credentials {
    std::string accessToken; // KHÔNG log, KHÔNG hiển thị
    std::optional<SysSeconds> expiresAt;
    std::string subscriptionType;
    std::string rateLimitTier;
};

Result<Credentials> parseCredentials(std::string_view json);

// "max" + "default_claude_max_5x" → "Max 5x"; "pro" → "Pro"; "team" → "Team".
std::string planDisplayName(std::string_view subscriptionType, std::string_view rateLimitTier);

// Response của GET /api/oauth/usage → các window chính thức (five_hour, seven_day, seven_day_opus, seven_day_sonnet).
Result<std::vector<UsageWindow>> parseUsageResponse(std::string_view json);

struct AssistantEvent {
    SysSeconds timestamp{};
    std::string messageId;
    std::int64_t tokens = 0; // input + output + cache_creation + cache_read
};

// Một dòng JSONL → event assistant (nullopt nếu không phải assistant hoặc hỏng).
std::optional<AssistantEvent> parseJsonlLine(std::string_view line);

struct LocalEstimate {
    std::optional<SysSeconds> windowStart;
    std::optional<SysSeconds> windowEnd;
    std::int64_t tokens = 0;
    int messages = 0;
    std::optional<SysSeconds> lastActivity;
};

// Tái dựng window đang hiệu lực tại `now` từ danh sách event (không cần sắp xếp trước, có dedup theo messageId).
// roundingMinutes > 0: làm tròn giờ bắt đầu window xuống bội số đó (calibration, xem docs/04-scheduler.md).
LocalEstimate estimateSessionWindow(std::vector<AssistantEvent> events, SysSeconds now, int windowMinutes = 300,
                                    int roundingMinutes = 0);

} // namespace aum::claude
