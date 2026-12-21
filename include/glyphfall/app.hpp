#pragma once
#include <glyphfall/core.hpp>
#include <nlohmann/json.hpp>
namespace gf {
using Json = nlohmann::json;
using Args = std::vector<std::string>;
struct Options {
    std::string command;
    Json values = Json::object();
    Args paths;
    Options(const Args&);
    std::string get(std::string key, std::string fallback = {}) const;
    bool has(std::string key) const { return values.contains(key); }
};
int integer(const std::string&, int lo, int hi);
double number(const std::string&, double lo, double hi);
Settings parseSettings(const Json&, Settings base = {});
Settings parseConfig(const Json&);
Json serializeSettings(const Settings&);
int capture(const Options&, const Path&);
int daemon(const Options&, const Path&);
int client(const Options&);
} // namespace gf
