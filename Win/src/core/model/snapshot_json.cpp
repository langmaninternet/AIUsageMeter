#include "model/snapshot_json.h"

#include "util/time.h"

namespace aum {

namespace {

json::Value optTime(const std::optional<SysSeconds>& t) {
    return t ? json::Value(timeutil::formatIso8601(*t)) : json::Value();
}

} // namespace

json::Value toJson(const UsageWindow& w) {
    auto v = json::Value::object();
    v.set("kind", toString(w.kind));
    v.set("label", w.label);
    v.set("usedPercent", w.usedPercent ? json::Value(*w.usedPercent) : json::Value());
    v.set("resetsAt", optTime(w.resetsAt));
    v.set("startedAt", optTime(w.startedAt));
    v.set("windowMinutes", w.windowMinutes ? json::Value(*w.windowMinutes) : json::Value());
    if (w.tokens) {
        v.set("tokens", json::Value(*w.tokens));
    }
    v.set("confidence", toString(w.confidence));
    return v;
}

json::Value toJson(const ProviderStatus& s) {
    auto v = json::Value::object();
    v.set("id", toString(s.id));
    v.set("name", displayName(s.id));
    v.set("installed", s.installed);
    v.set("authenticated", s.authenticated);
    v.set("runningProcesses", s.runningProcesses);
    v.set("plan", s.plan);
    auto windows = json::Value::array();
    for (const auto& w : s.windows) {
        windows.push(toJson(w));
    }
    v.set("windows", std::move(windows));
    v.set("fetchedAt", timeutil::formatIso8601(s.fetchedAt));
    v.set("dataAsOf", optTime(s.dataAsOf));
    if (s.lastError) {
        auto e = json::Value::object();
        e.set("code", toString(s.lastError->code));
        e.set("message", s.lastError->message);
        if (s.lastError->httpStatus) {
            e.set("httpStatus", s.lastError->httpStatus);
        }
        v.set("error", std::move(e));
    } else {
        v.set("error", json::Value());
    }
    return v;
}

json::Value toJson(const UsageSnapshot& s) {
    auto v = json::Value::object();
    v.set("takenAt", timeutil::formatIso8601(s.takenAt));
    auto arr = json::Value::array();
    for (const auto& p : s.providers) {
        arr.push(toJson(p));
    }
    v.set("providers", std::move(arr));
    return v;
}

} // namespace aum
