#include "model/types.h"

namespace aum {

const char* toString(ErrorCode code) {
    switch (code) {
    case ErrorCode::NotInstalled: return "not_installed";
    case ErrorCode::NotAuthenticated: return "not_authenticated";
    case ErrorCode::TokenExpired: return "token_expired";
    case ErrorCode::Network: return "network";
    case ErrorCode::Http: return "http";
    case ErrorCode::Parse: return "parse";
    case ErrorCode::Io: return "io";
    case ErrorCode::NoData: return "no_data";
    case ErrorCode::Unsupported: return "unsupported";
    case ErrorCode::Internal: return "internal";
    }
    return "internal";
}

const char* toString(ProviderId id) {
    switch (id) {
    case ProviderId::Claude: return "claude";
    case ProviderId::Codex: return "codex";
    }
    return "unknown";
}

const char* displayName(ProviderId id) {
    switch (id) {
    case ProviderId::Claude: return "Claude Code";
    case ProviderId::Codex: return "Codex";
    }
    return "?";
}

const char* toString(WindowKind kind) {
    switch (kind) {
    case WindowKind::Session5h: return "session_5h";
    case WindowKind::Weekly: return "weekly";
    case WindowKind::WeeklyModel: return "weekly_model";
    case WindowKind::Daily: return "daily";
    case WindowKind::Monthly: return "monthly";
    }
    return "unknown";
}

const char* toString(Confidence c) {
    switch (c) {
    case Confidence::Official: return "official";
    case Confidence::Estimated: return "estimated";
    case Confidence::Unknown: return "unknown";
    }
    return "unknown";
}

const UsageWindow* mostConstrained(const ProviderStatus& status) {
    const UsageWindow* best = nullptr;
    for (const auto& w : status.windows) {
        if (!w.usedPercent) {
            continue;
        }
        if (!best || *w.usedPercent > *best->usedPercent) {
            best = &w;
        }
    }
    if (!best && !status.windows.empty()) {
        best = &status.windows.front();
    }
    return best;
}

void expireWindows(std::vector<UsageWindow>& windows, SysSeconds now) {
    for (auto& w : windows) {
        if (w.resetsAt && *w.resetsAt <= now) {
            w.usedPercent = 0.0;
            w.resetsAt.reset();
            w.startedAt.reset();
            w.confidence = Confidence::Estimated;
        }
    }
}

} // namespace aum
