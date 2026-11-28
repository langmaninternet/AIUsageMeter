#pragma once

#include "usage/usage_service.h"

namespace aum::app {

int runStatus(UsageService& service, bool asJson);
void printUsage();

} // namespace aum::app
