#pragma once

// Display formatting (UI layer: conversion to local time happens here, docs AGENTS.md#technical-principles).

#include "model/types.h"

#include <string>

namespace aum::ui {

// "14:50" if within the next 24h, "Mon 14:00" if further out.
std::string localTime(SysSeconds t, SysSeconds now);

// "1:42" / "2d 3h"
std::string countdown(SysSeconds resetsAt, SysSeconds now);

// "68%", "~18%" (estimated), "—" (unknown)
std::string percentText(const UsageWindow& w);

// "1m", "12m", "3h" — age of the data
std::string ageText(SysSeconds dataAsOf, SysSeconds now);

// Short user-facing explanation of an error.
std::string errorText(const Error& e, ProviderId id);

// "1.2M", "850k", "920"
std::string compactNumber(long long n);

std::wstring widen(const std::string& s);

// Multi-line tooltip shared by the tray icon and the taskbar meter: one line per installed provider,
// "Claude Code 5h 42% · reset 14:50" (or the error). "AIUsageMeter" when there is nothing to show.
std::wstring usageSummary(const UsageSnapshot& snap, SysSeconds now);

} // namespace aum::ui
