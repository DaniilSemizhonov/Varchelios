#pragma once

#include "config/Config.h"
#include "core/RequestManager.h"

#include <string>

/// @brief Этап входа, независимый от представления пользователя.
enum class AuthStage { Waiting, Phone, Code, Password, Email, EmailCode, ConfirmDevice,
                       Registration, Premium, Ready, Closing, Closed, Unsupported };

/// @brief Состояние входа и дополнительная информация для отображения.
struct AuthView {
    AuthStage stage = AuthStage::Waiting;
    std::string detail;
    bool busy = false;
};

/// @brief Обрабатывает состояния входа и отправляет соответствующие запросы.
/// @see TelegramClient
class AuthorizationManager {
public:
    using Observer = std::function<void(const AuthView&)>;
    using Notice = std::function<void(std::string)>;

    /// @brief Подключает конфигурацию и обработчики интерфейса.
    /// @param requests Менеджер запросов TDLib.
    /// @param config Конфигурация приложения.
    /// @param observer Обработчик изменения состояния.
    /// @param notice Обработчик диагностического сообщения.
    AuthorizationManager(RequestManager& requests, Config config, Observer observer, Notice notice);

    /// @brief Применяет состояние из updateAuthorizationState.
    /// @param state Состояние TDLib.
    void update(const api::AuthorizationState& state);

    /// @brief Отправляет значение для текущего этапа входа.
    /// @param value Номер, код, пароль или адрес согласно текущему этапу.
    void submit(const std::string& value);

    /// @brief Запрашивает повторную доставку телефонного кода.
    void resend();

    /// @brief Создаёт аккаунт после явного принятия условий.
    /// @param firstName Имя.
    /// @param lastName Фамилия, может быть пустой.
    void registerAccount(const std::string& firstName, const std::string& lastName);

    /// @brief Возвращает текущее состояние для отображения.
    /// @return Состояние входа.
    const AuthView& view() const;

private:
    void publish(AuthStage stage, std::string detail = {});
    void send(api::object_ptr<api::Function> request);

    RequestManager& requests_;
    Config config_;
    Observer observer_;
    Notice notice_;
    AuthView view_;
    std::uint64_t generation_ = 0;
};
