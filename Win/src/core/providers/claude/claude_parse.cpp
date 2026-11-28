#include "providers/claude/claude_parse.h"

#include "util/json.h"
#include "util/time.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace aum::claude {

namespace {

std::string capitalize(std::string_view s) {
    std::string out(s);
    if (!out.empty()) {
        out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    }
    return out;
}

std::optional<UsageWindow> parseWindow(const json::Value& v, WindowKind kind, const char* label, int minutes) {
    if (!v.isObject()) {
        return std::nullopt; // null = window không áp dụng cho gói này
    }
    UsageWindow w;
    w.kind = kind;
    w.label = label;
    w.windowMinutes = minutes;
    w.confidence = Confidence::Official;
    if (auto u = v["utilization"].getNumber()) {
        w.usedPercent = std::clamp(*u, 0.0, 100.0);
    }
    if (auto r = v["resets_at"].getString()) {
        w.resetsAt = timeutil::parseIso8601(*r);
        if (w.resetsAt) {
            w.startedAt = *w.resetsAt - std::chrono::minutes(minutes);
        }
    }
    if (!w.usedPercent) {
        w.confidence = Confidence::Unknown;
    }
    return w;
}

} // namespace

Result<Credentials> parseCredentials(std::string_view text) {
    auto doc = json::parse(text);
    if (!doc) {
        return fail(ErrorCode::Parse, "credential file is not valid JSON");
    }
    const auto& oauth = (*doc)["claudeAiOauth"];
    if (!oauth.isObject()) {
        return fail(ErrorCode::NotAuthenticated, "no claudeAiOauth in credential file");
    }
    Credentials c;
    c.accessToken = oauth["accessToken"].asString();
    if (c.accessToken.empty()) {
        return fail(ErrorCode::NotAuthenticated, "no access token");
    }
    if (auto ms = oauth["expiresAt"].getInt()) {
        // Đã kiểm chứng: epoch mili giây. Phòng hờ trường hợp là giây.
        c.expiresAt = *ms > 100'000'000'000LL ? timeutil::fromUnixMillis(*ms) : timeutil::fromUnix(*ms);
    }
    c.subscriptionType = oauth["subscriptionType"].asString();
    c.rateLimitTier = oauth["rateLimitTier"].asString();
    return c;
}

std::string planDisplayName(std::string_view sub, std::string_view tier) {
    if (sub.empty()) {
        return {};
    }
    std::string name = capitalize(sub);
    if (sub == "max") {
        if (tier.find("20x") != std::string_view::npos) {
            name += " 20x";
        } else if (tier.find("5x") != std::string_view::npos) {
            name += " 5x";
        }
    }
    return name;
}

Result<std::vector<UsageWindow>> parseUsageResponse(std::string_view text) {
    auto doc = json::parse(text);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    if (!doc->isObject()) {
        return fail(ErrorCode::Parse, "usage response is not an object");
    }
    std::vector<UsageWindow> out;
    if (auto w = parseWindow((*doc)["five_hour"], WindowKind::Session5h, "5h", 300)) {
        out.push_back(std::move(*w));
    }
    if (auto w = parseWindow((*doc)["seven_day"], WindowKind::Weekly, "Tuần", 7 * 24 * 60)) {
        out.push_back(std::move(*w));
    }
    if (auto w = parseWindow((*doc)["seven_day_opus"], WindowKind::WeeklyModel, "Tuần · Opus", 7 * 24 * 60)) {
        out.push_back(std::move(*w));
    }
    if (auto w = parseWindow((*doc)["seven_day_sonnet"], WindowKind::WeeklyModel, "Tuần · Sonnet", 7 * 24 * 60)) {
        out.push_back(std::move(*w));
    }
    if (out.empty()) {
        return fail(ErrorCode::NoData, "usage response has no known windows");
    }
    return out;
}

std::optional<AssistantEvent> parseJsonlLine(std::string_view line) {
    // Lọc nhanh trước khi parse JSON cả dòng.
    if (line.find("\"assistant\"") == std::string_view::npos || line.find("\"usage\"") == std::string_view::npos) {
        return std::nullopt;
    }
    auto doc = json::parse(line);
    if (!doc || (*doc)["type"].asString() != "assistant") {
        return std::nullopt;
    }
    auto ts = timeutil::parseIso8601((*doc)["timestamp"].asString());
    if (!ts) {
        return std::nullopt;
    }
    const auto& msg = (*doc)["message"];
    const auto& usage = msg["usage"];
    if (!usage.isObject()) {
        return std::nullopt;
    }
    AssistantEvent e;
    e.timestamp = *ts;
    e.messageId = msg["id"].asString();
    if (e.messageId.empty()) {
        e.messageId = (*doc)["uuid"].asString();
    }
    auto n = [&](const char* k) { return usage[k].getInt().value_or(0); };
    e.tokens = n("input_tokens") + n("output_tokens") + n("cache_creation_input_tokens") + n("cache_read_input_tokens");
    return e;
}

LocalEstimate estimateSessionWindow(std::vector<AssistantEvent> events, SysSeconds now, int windowMinutes,
                                    int roundingMinutes) {
    std::sort(events.begin(), events.end(),
              [](const AssistantEvent& a, const AssistantEvent& b) { return a.timestamp < b.timestamp; });
    // Một message có nhiều dòng (mỗi content block một dòng) cùng message.id → chỉ tính một lần.
    std::unordered_set<std::string> seen;
    const auto length = std::chrono::minutes(windowMinutes);
    LocalEstimate cur;
    std::optional<SysSeconds> start, end;
    std::int64_t tokens = 0;
    int messages = 0;
    for (const auto& e : events) {
        if (e.timestamp > now) {
            continue;
        }
        if (!e.messageId.empty() && !seen.insert(e.messageId).second) {
            continue;
        }
        if (!end || e.timestamp >= *end) {
            auto s = e.timestamp;
            if (roundingMinutes > 0) {
                auto step = std::chrono::minutes(roundingMinutes);
                s = SysSeconds{std::chrono::floor<std::chrono::minutes>(s.time_since_epoch()) / step * step};
            }
            start = s;
            end = s + length;
            tokens = 0;
            messages = 0;
        }
        tokens += e.tokens;
        ++messages;
        cur.lastActivity = e.timestamp;
    }
    if (end && *end > now) {
        cur.windowStart = start;
        cur.windowEnd = end;
        cur.tokens = tokens;
        cur.messages = messages;
    }
    return cur;
}

} // namespace aum::claude
