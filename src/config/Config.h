#pragma once

#include <filesystem>
#include <string>

/// @brief Учётные данные приложения и пути к постоянному хранилищу.
struct Config {
    int apiId;
    std::string apiHash;
    std::filesystem::path databaseDirectory;
    std::filesystem::path filesDirectory;

    /// @brief Проверяет конфигурацию и выбирает каталоги TDLib.
    /// @param envFile Путь к .env. Относительные каталоги разрешаются рядом с ним.
    /// @return Проверенная конфигурация.
    /// @throws std::runtime_error Если файл или обязательные параметры некорректны.
    static Config load(const std::filesystem::path& envFile);
};
