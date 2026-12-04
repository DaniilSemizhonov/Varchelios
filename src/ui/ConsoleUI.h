#pragma once

#include "core/TelegramClient.h"
#include "ui/ConsoleInput.h"

/// @brief Терминальное представление. Хранит только состояние меню и снимок номеров чатов.
class ConsoleUI {
public:
    /// @brief Подключает интерфейс к ядру.
    /// @param config Проверенная конфигурация.
    /// @param debug Включает диагностику запросов.
    ConsoleUI(Config config, bool debug);

    /// @brief Запускает цикл событий и ждёт штатного закрытия TDLib.
    /// @return Код завершения программы.
    int run();

private:
    enum class Screen { Menu, Chats, Search, Results, Chat };
    void authChanged(const AuthView& auth);
    void notice(const std::string& text);
    void onHistory(std::vector<MessageView> messages, bool older, bool atEnd);
    void printMessage(const MessageView& message);
    void menu();
    void showList(std::vector<ChatSummary> chats, bool searchResults);
    void loadList();
    void back();
    void openChat(const ChatSummary& chat);
    void exit();
    void help();
    void command(const std::string& line);
    void authCommand(const std::string& line);
    void prompt();

    ConsoleInput input_;
    TelegramClient client_;
    Screen screen_ = Screen::Menu;
    std::vector<ChatSummary> numbered_;
    AuthStage stage_ = AuthStage::Waiting;
    bool leaving_ = false;
    bool hadReady_ = false;
    bool pending_ = false;
    bool needsPrompt_ = false;
    int exitCode_ = 0;
    std::uint64_t navigation_ = 0;
};
