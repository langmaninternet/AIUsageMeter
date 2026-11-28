#pragma once

#include "platform/platform.h"
#include "usage/usage_service.h"

#include <windows.h>

namespace aum::ui {

// Runs the widget app (message loop). Returns the exit code.
int runApp(HINSTANCE instance, UsageService& service, IEnvironment& env);

} // namespace aum::ui
