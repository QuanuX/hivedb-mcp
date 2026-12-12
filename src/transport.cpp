// Copyright (c) 2026 QuanuX
// SPDX-License-Identifier: AGPL-3.0-only
#include "transport.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iostream>
#include <regex>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace hive_mcp {
namespace {
using Json = nlohmann::json;
constexpr std::size_t max_line = 64 * 1024;
constexpr std::size_t max_reply = 1024 * 1024;
constexpr std::array<std::string_view, 4> versions{
    "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

struct InvalidFrame {};

Json parse_frame(const std::string& line) {
    // Reject ambiguous keys before constructing an object with last-key-wins semantics.
    std::vector<std::set<std::string>> keys;
    using Event = Json::parse_event_t;
    return Json::parse(line, [&](int depth, Event event, Json& value) {
        if (depth > 32) throw InvalidFrame{};
        if (event == Event::object_start) keys.emplace_back();
        if (event == Event::object_end) keys.pop_back();
        if (event == Event::key && !keys.back().insert(value.get<std::string>()).second)
            throw InvalidFrame{};
        return true;
    });
}

Json error(const Json& id, int code, const char* message) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}};
}

Json reply(const Json& id, Json result) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
}

Json tool_result(std::string text, bool failed) {
    return {{"content", Json::array({{{"type", "text"}, {"text", std::move(text)}}})},
            {"isError", failed}};
}

bool valid_value(const Json& value, const Json& rule) {
    const auto& type = rule.at("type");
    if (rule.contains("enum")) {
        const auto& choices = rule.at("enum");
        if (std::find(choices.begin(), choices.end(), value) == choices.end()) return false;
    }
    if (type == "boolean") return value.is_boolean();
    if (type == "string") {
        if (!value.is_string()) return false;
        const auto& text = value.get_ref<const std::string&>();
        // Only short identifiers reach the fixed server-owned regular expressions.
        if (text.size() > 1024) return false;
        if (rule.contains("minLength") || rule.contains("maxLength")) {
            const auto length = std::count_if(text.begin(), text.end(), [](unsigned char c) {
                return (c & 0xc0) != 0x80;
            });
            if (length < rule.value("minLength", 0) || length > rule.value("maxLength", 1024))
                return false;
        }
        return !rule.contains("pattern") ||
               std::regex_search(text, std::regex(rule.at("pattern").get<std::string>()));
    }
    if (type == "integer") {
        if (!value.is_number_integer()) return false;
    } else if (type != "number" || !value.is_number()) {
        return false;
    }
    const auto n = value.get<long double>();
    return (!rule.contains("minimum") || n >= rule.at("minimum").get<long double>()) &&
           (!rule.contains("maximum") || n <= rule.at("maximum").get<long double>());
}

bool valid_arguments(const Json& args, const Json& schema) {
    if (schema.contains("required")) {
        for (const auto& key : schema.at("required"))
            if (!args.contains(key.get<std::string>())) return false;
    }
    for (const auto& [key, value] : args.items()) {
        const auto& fields = schema.at("properties");
        if (!fields.contains(key) || !valid_value(value, fields.at(key))) return false;
    }
    return true;
}

bool keys_allowed(const Json& params, std::initializer_list<std::string_view> allowed) {
    for (const auto& [key, value] : params.items()) {
        if (key == "_meta" && value.is_object()) continue;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) return false;
    }
    return true;
}

class Session {
    enum class Stage { fresh, initializing, ready };
    Stage stage = Stage::fresh;
    std::string version;
    const Json& tools;
    Handler call;

    Json initialize(const Json& id, const Json& params) {
        if (stage != Stage::fresh) return error(id, -32600, "Already initialized");
        if (!params.contains("protocolVersion") || !params.at("protocolVersion").is_string() ||
            !params.contains("capabilities") || !params.at("capabilities").is_object() ||
            !params.contains("clientInfo") || !params.at("clientInfo").is_object())
            return error(id, -32602, "Invalid initialization parameters");
        const auto& client = params.at("clientInfo");
        if (!client.contains("name") || !client.at("name").is_string() ||
            !client.contains("version") || !client.at("version").is_string())
            return error(id, -32602, "Invalid client information");
        version = params.at("protocolVersion").get<std::string>();
        if (std::find(versions.begin(), versions.end(), version) == versions.end())
            version = versions.front();
        stage = Stage::initializing;
        return reply(id, {{"protocolVersion", version},
                          {"capabilities", {{"tools", {{"listChanged", false}}}}},
                          {"serverInfo", {{"name", "hivedb-mcp"}, {"version", "0.1.0"}}}});
    }

    Json invoke(const Json& id, const Json& params) const {
        if (!keys_allowed(params, {"name", "arguments"}) ||
            !params.contains("name") || !params.at("name").is_string() ||
            (params.contains("arguments") && !params.at("arguments").is_object()))
            return error(id, -32602, "Expected a tool name and an arguments object");
        const auto& name = params.at("name").get_ref<const std::string&>();
        const auto tool = std::find_if(tools.begin(), tools.end(), [&](const Json& item) {
            return item.at("name") == name;
        });
        if (tool == tools.end()) return error(id, -32602, "Unknown tool");
        const auto args = params.value("arguments", Json::object());
        if (!valid_arguments(args, tool->at("inputSchema")))
            return reply(id, tool_result("Invalid arguments. Check required fields, types and ranges in tools/list.", true));
        try {
            auto data = call(name, args);
            if (!data.is_object()) return error(id, -32603, "Invalid tool result");
            auto result = tool_result(data.dump(), false);
            if (version == "2025-11-25" || version == "2025-06-18")
                result["structuredContent"] = std::move(data);
            return reply(id, std::move(result));
        } catch (const std::exception&) {
            // Filesystem exceptions can contain private paths or untrusted capture values.
            return reply(id, tool_result("HiveDB read failed. Check the selected capture and query bounds.", true));
        }
    }

    Json dispatch(const Json& request) {
        if (!request.is_object() || !request.contains("jsonrpc") || request.at("jsonrpc") != "2.0")
            return error(nullptr, -32600, "Invalid request");
        if (!request.contains("method") || !request.at("method").is_string()) {
            // This server never initiates requests. Do not respond to a client response.
            if (request.contains("result") || request.contains("error")) return nullptr;
            return error(nullptr, -32600, "Invalid request");
        }
        const auto& method = request.at("method");
        const auto params = request.value("params", Json::object());
        if (!request.contains("id")) {
            if (stage == Stage::initializing && method == "notifications/initialized" &&
                params.is_object() && keys_allowed(params, {}))
                stage = Stage::ready;
            return nullptr;
        }
        const auto& id = request.at("id");
        if (!id.is_string() && !id.is_number_integer()) return error(nullptr, -32600, "Invalid request id");
        if (request.contains("result") || request.contains("error")) return error(id, -32600, "Invalid request");
        if (!params.is_object()) return error(id, -32602, "Expected named parameters");
        if (method == "initialize") return initialize(id, params);
        if (method == "ping") return reply(id, Json::object());
        if (stage != Stage::ready) return error(id, -32002, "Server not initialized");
        if (method == "tools/list") {
            if (!keys_allowed(params, {"cursor"}) || (params.contains("cursor") && params.at("cursor") != ""))
                return error(id, -32602, "No additional pages");
            return reply(id, {{"tools", tools}});
        }
        if (method == "tools/call") return invoke(id, params);
        return error(id, -32601, "Method not found");
    }

public:
    Session(const Json& definitions, Handler handler) : tools(definitions), call(std::move(handler)) {}

    Json handle(const Json& frame) {
        // Only the March 2025 revision accepts JSON-RPC batches.
        if (!frame.is_array() || version != "2025-03-26") return dispatch(frame);
        if (frame.empty() || frame.size() > 32) return error(nullptr, -32600, "Invalid batch size");
        auto replies = Json::array();
        std::size_t used = 0;
        for (const auto& request : frame) {
            auto result = dispatch(request);
            if (result.is_null()) continue;
            used += result.dump().size() + 1;
            if (used >= max_reply) return error(nullptr, -32603, "Batch reply too large");
            replies.push_back(std::move(result));
        }
        return replies.empty() ? Json(nullptr) : replies;
    }
};

std::string process(Session& session, const std::string& line) {
    // A raw NUL can otherwise be mistaken for end-of-input by a JSON lexer.
    if (line.find('\0') != std::string::npos) return error(nullptr, -32700, "Parse error").dump();
    Json request;
    try {
        request = parse_frame(line);
    } catch (const InvalidFrame&) {
        return error(nullptr, -32700, "Duplicate key or excessive nesting").dump();
    } catch (const Json::exception&) {
        return error(nullptr, -32700, "Parse error").dump();
    }
    try {
        const auto response = session.handle(request);
        if (response.is_null()) return {};
        auto wire = response.dump();
        if (wire.size() <= max_reply) return wire;
        return error(response.at("id"), -32603, "Reply too large").dump();
    } catch (const std::exception&) {
        return error(request.is_object() ? request.value("id", Json(nullptr)) : Json(nullptr),
                     -32603, "Internal error").dump();
    }
}
} // namespace

int serve(const Json& tools, Handler call) {
    std::cin.tie(nullptr);
    Session session(tools, std::move(call));
    std::string line;
    for (;;) {
        line.clear();
        bool overflow = false;
        char ch{};
        while (std::cin.get(ch) && ch != '\n') {
            if (line.size() < max_line) line.push_back(ch);
            else overflow = true; // Drain the rest of the line without growing the buffer.
        }
        if (std::cin.bad()) return 1;
        if (line.empty() && std::cin.eof()) return 0;
        const auto wire = overflow ? error(nullptr, -32700, "Frame exceeds 64 KiB").dump()
                                   : process(session, line);
        if (!wire.empty() && !(std::cout << wire << '\n' << std::flush)) return 1;
        if (std::cin.eof()) return 0;
    }
}
} // namespace hive_mcp
