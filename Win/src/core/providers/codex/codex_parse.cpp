#include "providers/codex/codex_parse.h"

#include "util/json.h"
#include "util/jwt.h"
#include "util/time.h"

#include <algorithm>
#include <cctype>

namespace aum::codex {

namespace {

std::optional<RateLimit> parseSessionLimit(const json::Value& v, SysSeconds eventTime) {
    if (!v.isObject()) {
        return std::nullopt;
    }
    auto used = v["used_percent"].getNumber();
    auto minutes = v["window_minutes"].getInt();
    if (!used || !minutes || *minutes <= 0) {
        return std::nullopt;
    }
    RateLimit r;
    r.usedPercent = std::clamp(*used, 0.0, 100.0);
    r.windowMinutes = static_cast<int>(*minutes);
    if (auto at = v["resets_at"].getInt()) {
        r.resetsAt = timeutil::fromUnix(*at); // verified: epoch seconds
    } else if (auto in = v["resets_in_seconds"].getInt()) {
        r.resetsAt = eventTime + std::chrono::seconds(*in); // older format
    }
    return r;
}

std::optional<RateLimit> parseLiveLimit(const json::Value& v, SysSeconds fetchedAt) {
    if (!v.isObject()) {
        return std::nullopt;
    }
    auto used = v["used_percent"].getNumber();
    auto secs = v["limit_window_seconds"].getInt();
    if (!used || !secs || *secs <= 0) {
        return std::nullopt;
    }
    RateLimit r;
    r.usedPercent = std::clamp(*used, 0.0, 100.0);
    r.windowMinutes = static_cast<int>(*secs / 60);
    if (auto at = v["reset_at"].getInt()) {
        r.resetsAt = timeutil::fromUnix(*at);
    } else if (auto after = v["reset_after_seconds"].getInt()) {
        r.resetsAt = fetchedAt + std::chrono::seconds(*after);
    }
    return r;
}

} // namespace

std::optional<RateLimitEvent> parseJsonlLine(std::string_view line) {
    if (line.find("\"rate_limits\"") == std::string_view::npos) {
        return std::nullopt;
    }
    auto doc = json::parse(line);
    if (!doc) {
        return std::nullopt;
    }
    const auto& payload = (*doc)["payload"];
    if (payload["type"].asString() != "token_count") {
        return std::nullopt;
    }
    const auto& rl = payload["rate_limits"];
    if (!rl.isObject()) {
        return std::nullopt;
    }
    // Events with another limit_id (e.g. "premium") have primary/secondary = null: skip them.
    if (auto id = rl["limit_id"].getString(); id && *id != "codex") {
        return std::nullopt;
    }
    auto ts = timeutil::parseIso8601((*doc)["timestamp"].asString());
    if (!ts) {
        return std::nullopt;
    }
    RateLimitEvent ev;
    ev.timestamp = *ts;
    ev.planType = rl["plan_type"].asString();
    for (const char* key : {"primary", "secondary"}) {
        if (auto r = parseSessionLimit(rl[key], *ts)) {
            ev.limits.push_back(*r);
        }
    }
    if (ev.limits.empty()) {
        return std::nullopt;
    }
    return ev;
}

std::optional<RateLimitEvent> parseLiveUsage(std::string_view text, SysSeconds fetchedAt) {
    auto doc = json::parse(text);
    if (!doc) {
        return std::nullopt;
    }
    const auto& rl = (*doc)["rate_limit"];
    if (!rl.isObject()) {
        return std::nullopt;
    }
    RateLimitEvent ev;
    ev.timestamp = fetchedAt;
    ev.planType = (*doc)["plan_type"].asString();
    for (const char* key : {"primary_window", "secondary_window"}) {
        if (auto r = parseLiveLimit(rl[key], fetchedAt)) {
            ev.limits.push_back(*r);
        }
    }
    if (ev.limits.empty()) {
        return std::nullopt;
    }
    return ev;
}

std::optional<Auth> parseAuth(std::string_view text, SysSeconds now) {
    auto doc = json::parse(text);
    if (!doc) {
        return std::nullopt;
    }
    const auto& tokens = (*doc)["tokens"];
    Auth a{tokens["access_token"].asString(), tokens["account_id"].asString()};
    if (a.accessToken.empty() || a.accountId.empty()) {
        return std::nullopt;
    }
    auto exp = jwt::expiry(a.accessToken);
    if (!exp || *exp < timeutil::toUnix(now) + 60) {
        return std::nullopt;
    }
    return a;
}

std::vector<UsageWindow> toWindows(const RateLimitEvent& ev, SysSeconds now) {
    std::vector<UsageWindow> out;
    for (const auto& r : ev.limits) {
        UsageWindow w;
        w.windowMinutes = r.windowMinutes;
        // Classify by window length, not by the name primary/secondary.
        if (r.windowMinutes <= 6 * 60) {
            w.kind = WindowKind::Session5h;
            w.label = r.windowMinutes == 300 ? "5h" : std::to_string(r.windowMinutes / 60) + "h";
        } else if (r.windowMinutes <= 24 * 60) {
            w.kind = WindowKind::Daily;
            w.label = "Day";
        } else if (r.windowMinutes <= 8 * 24 * 60) {
            w.kind = WindowKind::Weekly;
            w.label = "Week";
        } else {
            w.kind = WindowKind::Monthly;
            w.label = "Month";
        }
        w.usedPercent = r.usedPercent;
        w.resetsAt = r.resetsAt;
        w.confidence = Confidence::Official;
        if (r.resetsAt) {
            w.startedAt = *r.resetsAt - std::chrono::minutes(r.windowMinutes);
        }
        out.push_back(std::move(w));
    }
    expireWindows(out, now);
    std::stable_sort(out.begin(), out.end(), [](const UsageWindow& a, const UsageWindow& b) {
        return a.windowMinutes.value_or(0) < b.windowMinutes.value_or(0);
    });
    return out;
}

std::string planDisplayName(std::string_view planType) {
    std::string s(planType);
    if (!s.empty()) {
        s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    }
    return s;
}

} // namespace aum::codex
