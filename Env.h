#pragma once

#include <fstream>
#include <string>
#include <map>
#include <stdexcept>

inline std::map<std::string, std::string> loadEnv(
    const std::string& filename = ".env"
) {
    std::map<std::string, std::string> env;
    std::ifstream file(filename);

    if (!file.is_open()) {
        throw std::runtime_error("Cannot open " + filename);
    }

    auto trim = [](const std::string& s) {
        auto first = s.find_first_not_of(" \t\r\n");

        if (first == std::string::npos)
            return std::string{};

        auto last = s.find_last_not_of(" \t\r\n");

        return s.substr(first, last - first + 1);
    };

    std::string line;

    while (std::getline(file, line)) {
        line = trim(line);

        if (line.empty() || line[0] == '#')
            continue;

        auto pos = line.find('=');

        if (pos == std::string::npos)
            continue;

        auto key = trim(line.substr(0, pos));
        auto value = trim(line.substr(pos + 1));

        env[key] = value;
    }

    return env;
}