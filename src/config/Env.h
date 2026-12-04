#pragma once

#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

/// @brief Удаляет пробелы по краям строки, сохраняя исходные байты UTF-8.
/// @param text Исходная строка.
/// @return Представление строки без пробелов по краям.
inline std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == text.npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

/// @brief Читает пары KEY=VALUE из файла окружения.
/// @param filename Путь к файлу.
/// @return Пары ключей и значений.
/// @throws std::runtime_error При ошибке чтения или синтаксиса.
inline std::map<std::string, std::string> loadEnv(const std::filesystem::path& filename) {
    std::ifstream file(filename);
    if (!file) {
        throw std::runtime_error("Не удалось открыть .env. Создайте его по .env.example.");
    }

    std::map<std::string, std::string> env;
    std::string line;
    while (std::getline(file, line)) {
        const auto entry = trim(line);
        if (entry.empty() || entry.front() == '#') {
            continue;
        }

        const auto separator = entry.find('=');
        if (separator == entry.npos || trim(entry.substr(0, separator)).empty()) {
            throw std::runtime_error("В .env ожидается строка KEY=VALUE.");
        }
        auto value = trim(entry.substr(separator + 1));
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
            value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        }
        env[std::string(trim(entry.substr(0, separator)))] = value;
    }
    if (file.bad()) {
        throw std::runtime_error("Ошибка чтения .env.");
    }
    return env;
}
