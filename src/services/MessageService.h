#pragma once

#include "services/ChatService.h"

/// @brief Данные сообщения для консоли или будущего графического представления.
struct MessageView {
    /// @brief Итоговое или промежуточное состояние доставки.
    enum class Delivery { Sent, Pending, Failed };


    TelegramId id;
    TelegramId chatId;
    std::int32_t timestamp;
    std::string sender;
    std::string text;
    Delivery delivery;
};

/// @brief Управляет открытым чатом, страницами истории и результатами отправки.
class MessageService {
public:
    using Notice = std::function<void(std::string)>;
    using History = std::function<void(std::vector<MessageView>, bool older, bool atEnd)>;
    using Incoming = std::function<void(MessageView)>;

    /// @brief Подключает транспорт и справочник отправителей.
    /// @param requests Менеджер запросов.
    /// @param chats Источник имён отправителей.
    /// @param notice Обработчик статуса отправки и ошибок.
    /// @param history Обработчик готовой страницы.
    /// @param incoming Обработчик новых сообщений.
    MessageService(RequestManager& requests, const ChatService& chats, Notice notice,
                   History history, Incoming incoming);

    /// @brief Открывает чат и загружает последние сообщения.
    /// @param id Чат для открытия.
    void open(TelegramId id);

    /// @brief Закрывает представление чата и отменяет показ запоздавших ответов.
    void close();

    /// @brief Загружает до 20 сообщений перед последней отображённой страницей.
    void more();

    /// @brief Повторно загружает последние 20 сообщений.
    void refresh();

    /// @brief Отправляет обычный текст в текущий чат.
    /// @param text Текст в UTF-8.
    void sendText(const std::string& text);

    /// @brief Обрабатывает новые сообщения и итоговые статусы отправки.
    /// @param event Обновление TDLib.
    void update(const api::Object& event);

private:
    struct Page {
        std::vector<MessageView> messages;
        TelegramId cursor;
        bool older;
    };

    void beginPage(bool older);
    void fetch(Page page);
    void finish(Page page, bool atEnd);
    void view(std::vector<TelegramId> ids);
    void deliver(const api::message& message);
    MessageView describe(const api::message& message) const;

    RequestManager& requests_;
    const ChatService& chats_;
    Notice notice_;
    History history_;
    Incoming incoming_;
    TelegramId active_ = 0;
    TelegramId oldest_ = 0;
    std::uint64_t generation_ = 0;
    bool fetching_ = false;
    bool atEnd_ = false;
    std::size_t sending_ = 0;
    std::vector<TelegramId> shownDuringPage_;
};
