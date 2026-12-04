#pragma once

#include <memory>
#include <string>

/// @brief Читает строки UTF-8 без блокировки цикла событий и управляет эхом TTY.
class ConsoleInput {
public:
    /// @brief Результат одной попытки чтения.
    enum class Result { Pending, Line, End, TooLong };

    /// @brief Подключает стандартный ввод.
    ConsoleInput();

    /// @brief Восстанавливает настройки терминала.
    ~ConsoleInput();

    /// @brief Переключает отображение ввода в интерактивном терминале.
    /// @param secret Скрывать ввод пароля или кода.
    void setSecret(bool secret);

    /// @brief Возвращает очередную строку, если она доступна.
    /// @param line Буфер готовой строки.
    /// @return Статус чтения.
    Result next(std::string& line);

private:
    struct State;
    std::unique_ptr<State> state_;
};
