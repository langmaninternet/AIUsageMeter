#pragma once

// Định dạng hiển thị (tầng UI: đổi sang giờ địa phương ở đây, docs AGENTS.md#nguyên-tắc-kỹ-thuật).

#include "model/types.h"

#include <string>

namespace aum::ui {

// "14:50" nếu trong 24h tới, "T2 14:00" nếu xa hơn.
std::string localTime(SysSeconds t, SysSeconds now);

// "1:42" / "2d 3h"
std::string countdown(SysSeconds resetsAt, SysSeconds now);

// "68%", "~18%" (ước tính), "—" (không rõ)
std::string percentText(const UsageWindow& w);

// "1m", "12m", "3h" — tuổi của số liệu
std::string ageText(SysSeconds dataAsOf, SysSeconds now);

// Câu giải thích lỗi ngắn bằng tiếng Việt cho người dùng.
std::string errorText(const Error& e, ProviderId id);

// "1.2M", "850k", "920"
std::string compactNumber(long long n);

std::wstring widen(const std::string& s);

} // namespace aum::ui
