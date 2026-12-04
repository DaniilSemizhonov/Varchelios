#pragma once

#include "core/RequestManager.h"

#include <vector>

using TelegramId = std::int64_t;

/// @brief Название, счётчик непрочитанных и порядок чата в основном списке.
struct ChatSummary {
    TelegramId id = 0;
    std::string title;
    int unread = 0;
    std::int64_t order = 0;
};

/// @brief Хранит лёгкие сведения о чатах и пользователях, полученные через обновления TDLib.
class ChatService {
public:
    using ListHandler = std::function<void(std::vector<ChatSummary>, std::string)>;
    using ChatHandler = std::function<void(ChatSummary, std::string)>;
    using AccountHandler = std::function<void(std::string, std::string)>;

    /// @brief Подключает менеджер запросов.
    /// @param requests Менеджер запросов TDLib.
    explicit ChatService(RequestManager& requests);

    /// @brief Обновляет кэш названий, счётчиков и позиций.
    /// @param event Обновление TDLib.
    void update(const api::Object& event);

    /// @brief Подгружает порцию чатов из основного списка и возвращает весь загруженный список.
    /// @param handler Обработчик списка и ошибки. Пустая строка означает успех.
    void loadMain(ListHandler handler);

    /// @brief Ищет чаты на устройстве и сервере средствами TDLib.
    /// @param query Часть названия или имени пользователя.
    /// @param handler Обработчик результатов и ошибки.
    void search(const std::string& query, ListHandler handler);

    /// @brief Находит или создаёт чат пользователя с самим собой.
    /// @param handler Обработчик чата и ошибки.
    void saved(ChatHandler handler);

    /// @brief Загружает имя, username и ID текущего аккаунта.
    /// @param handler Обработчик сведений и ошибки.
    void account(AccountHandler handler);

    /// @brief Возвращает загруженные чаты по убыванию пары (order, id).
    /// @return Снимок списка в порядке Telegram.
    std::vector<ChatSummary> mainList() const;

    /// @brief Возвращает название чата или запасную подпись.
    /// @param id Идентификатор чата.
    /// @return Название.
    std::string title(TelegramId id) const;

    /// @brief Разрешает отправителя по кэшу пользователей и чатов.
    /// @param source Отправитель сообщения.
    /// @return Имя или запасная подпись.
    std::string sender(const api::MessageSender* source) const;

private:
    void store(const api::chat& chat);
    void updatePosition(TelegramId id, const api::chatPosition* position);
    void readPositions(TelegramId id, const api::array<api::object_ptr<api::chatPosition>>& positions);
    void getMe(std::function<void(const api::user*, std::string)> handler);

    RequestManager& requests_;
    std::unordered_map<TelegramId, ChatSummary> chats_;
    std::unordered_map<TelegramId, std::string> users_;
    TelegramId self_ = 0;
    bool mainComplete_ = false;
};
