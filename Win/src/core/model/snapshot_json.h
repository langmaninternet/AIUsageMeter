#pragma once

#include "model/types.h"
#include "util/json.h"

namespace aum {

json::Value toJson(const UsageWindow& w);
json::Value toJson(const ProviderStatus& s);
json::Value toJson(const UsageSnapshot& s);

} // namespace aum
