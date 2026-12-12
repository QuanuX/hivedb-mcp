// Copyright (c) 2026 QuanuX
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <functional>
#include <string>
#include <nlohmann/json.hpp>

namespace hive_mcp {
// Arguments are checked against the advertised flat input schema before dispatch.
// The handler returns a result object. Exceptions never cross the wire.
using Handler = std::function<nlohmann::json(const std::string&, const nlohmann::json&)>;
int serve(const nlohmann::json& tools, Handler call);
} // namespace hive_mcp
