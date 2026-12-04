#include "config/Config.h"
#include "config/Env.h"

#include <algorithm>
#include <charconv>
#include <utility>

namespace fs = std::filesystem;

namespace {
fs::path configuredPath(const fs::path& base, const std::string& value, const fs::path& fallback) {
    if (value.empty()) {
        return fallback;
    }
    return base / fs::path(std::u8string(value.begin(), value.end()));
}
}

Config Config::load(const fs::path& envFile) {
    auto env = loadEnv(envFile);
    const auto& id = env["API_ID"];
    int apiId = 0;
    const auto [end, error] = std::from_chars(id.data(), id.data() + id.size(), apiId);
    if (error != std::errc{} || end != id.data() + id.size() || apiId <= 0) {
        throw std::runtime_error("API_ID в .env должен быть положительным целым числом.");
    }
    auto& hash = env["API_HASH"];
    if (hash.size() != 32 || !std::ranges::all_of(hash, [](char c) {
            return std::string_view("0123456789abcdefABCDEF").find(c) != std::string_view::npos;
        })) {
        throw std::runtime_error("API_HASH в .env должен содержать 32 шестнадцатеричных символа.");
    }

    const auto base = fs::absolute(envFile).parent_path();
    const auto modern = base / "tdlib";
    const auto legacy = base / "b";
    // Старый многосимвольный литерал 'tdlib' преобразовывался в символ b.
    const auto hasDatabase = [](const fs::path& directory) {
        return fs::exists(directory / "td.binlog") || fs::exists(directory / "db.sqlite");
    };
    const bool useLegacy = !hasDatabase(modern) && hasDatabase(legacy);
    auto database = configuredPath(base, env["TDLIB_DATABASE_DIR"], useLegacy ? legacy : modern);
    auto files = configuredPath(base, env["TDLIB_FILES_DIR"], database);
    return {apiId, std::move(hash), std::move(database), std::move(files)};
}
