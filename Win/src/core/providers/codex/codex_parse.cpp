#include "providers/codex/codex_parse.h"

#include "util/json.h"
#include "util/time.h"

#include <algorithm>
#include <cctype>

namespace aum::codex {

namespace {

std::optional<RateLimit> parseLimit(const json::Value& v, SysSeconds eventTime) {
    if (!v.isObject()) {
        return std::nullopt;
    }
    RateLimit r;
    auto used = v["used_percent"].getNumber();
    auto minutes = v["window_minutes"].getInt();
    if (!used || !minutes || *minutes <= 0) {
        return std::nullopt;
    }
    r.usedPercent = std::clamp(*used, 0.0, 100.0);
    r.windowMinutes = static_cast<int>(*minutes);
    if (auto at = v["resets_at"].getInt()) {
        r.resetsAt = timeutil::fromUnix(*at); // đã kiểm chứng: epoch giây
    } else if (auto in = v["resets_in_seconds"].getInt()) {
        r.resetsAt = eventTime + std::chrono::seconds(*in); // định dạng cũ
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
    // Có event limit_id khác (ví dụ "premium") với primary/secondary = null: bỏ qua.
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
        if (auto r = parseLimit(rl[key], *ts)) {
            ev.limits.push_back(*r);
        }
    }
    if (ev.limits.empty()) {
        return std::nullopt;
    }
    return ev;
}

std::vector<UsageWindow> toWindows(const RateLimitEvent& ev, SysSeconds now) {
    std::vector<UsageWindow> out;
    for (const auto& r : ev.limits) {
        UsageWindow w;
        w.windowMinutes = r.windowMinutes;
        // Phân loại theo độ dài window, không theo tên primary/secondary.
        if (r.windowMinutes <= 6 * 60) {
            w.kind = WindowKind::Session5h;
            w.label = r.windowMinutes == 300 ? "5h" : std::to_string(r.windowMinutes / 60) + "h";
        } else if (r.windowMinutes <= 24 * 60) {
            w.kind = WindowKind::Daily;
            w.label = "Ngày";
        } else if (r.windowMinutes <= 8 * 24 * 60) {
            w.kind = WindowKind::Weekly;
            w.label = "Tuần";
        } else {
            w.kind = WindowKind::Monthly;
            w.label = "Tháng";
        }
        w.usedPercent = r.usedPercent;
        w.resetsAt = r.resetsAt;
        w.confidence = Confidence::Official;
        if (r.resetsAt) {
            w.startedAt = *r.resetsAt - std::chrono::minutes(r.windowMinutes);
            if (*r.resetsAt <= now) {
                // Số liệu chỉ mới bằng lần cuối Codex chạy; window đó đã hết hạn → coi như đã reset.
                w.usedPercent = 0.0;
                w.resetsAt.reset();
                w.startedAt.reset();
                w.confidence = Confidence::Estimated;
            }
        }
        out.push_back(std::move(w));
    }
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
