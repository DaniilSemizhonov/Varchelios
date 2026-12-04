#pragma once

#include "core/AuthorizationManager.h"
#include "services/MessageService.h"

/// @brief Точка входа ядра. Принимает события TDLib и направляет их в сервисы.
/// @note Вызывайте методы и обработчики последовательно из потока цикла событий.
///       Для Qt/QML можно вызывать step(0) по таймеру или вынести клиент в поток с Qt signals.
class TelegramClient {
public:
    /// @brief Обработчики, через которые ядро сообщает о событиях.
    struct Events {
        AuthorizationManager::Observer authorization;
        MessageService::Notice notice;
        MessageService::History history;
        MessageService::Incoming incoming;
    };

    /// @brief Создаёт сервисы и подключает подписчиков.
    /// @param config Конфигурация приложения.
    /// @param debug Включает диагностику транспорта.
    /// @param events Обработчики событий приложения.
    TelegramClient(Config config, bool debug, Events events);

    /// @brief Запускает экземпляр TDLib первым запросом.
    void start();

    /// @brief Обрабатывает очередное событие TDLib.
    /// @param timeout Максимальное время ожидания в секундах.
    void step(double timeout);

    /// @brief Запрашивает сохранение базы и закрытие соединения.
    void close();

    /// @brief Проверяет, получено ли состояние Closed.
    /// @return true после закрытия TDLib.
    bool closed() const;

    /// @brief Предоставляет операции авторизации.
    /// @return Менеджер авторизации.
    AuthorizationManager& authorization() { return authorization_; }

    /// @brief Предоставляет операции списка чатов.
    /// @return Сервис чатов.
    ChatService& chats() { return chats_; }

    /// @brief Предоставляет операции текущего чата.
    /// @return Сервис сообщений.
    MessageService& messages() { return messages_; }

private:
    void update(const api::Object& event);

    RequestManager requests_;
    AuthorizationManager authorization_;
    ChatService chats_;
    MessageService messages_;
    bool closing_ = false;
};
