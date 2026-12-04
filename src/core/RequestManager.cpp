#include "core/RequestManager.h"

#include <iostream>
#include <string_view>

RequestManager::RequestManager(bool debug)
    : clientId_([this] {
        td::ClientManager::execute(api::make_object<api::setLogStream>(
            api::make_object<api::logStreamEmpty>()));
        td::ClientManager::execute(api::make_object<api::setLogVerbosityLevel>(0));
        return manager_.create_client_id();
    }()), debug_(debug) {}

void RequestManager::send(api::object_ptr<api::Function> request, Handler handler) {
    const auto id = ++nextId_;
    if (debug_) {
        std::clog << "[TDLib] запрос " << id << ", тип " << request->get_id() << '\n';
    }
    if (handler) {
        pending_.emplace(id, std::move(handler));
    }
    manager_.send(clientId_, id, std::move(request));
}

void RequestManager::step(double timeout, const Handler& update) {
    auto response = manager_.receive(timeout);
    if (!response.object || response.client_id != clientId_) {
        return;
    }
    if (debug_ && response.request_id != 0) {
        std::clog << "[TDLib] ответ " << response.request_id
                  << ", тип " << response.object->get_id() << '\n';
    }
    if (response.request_id == 0) {
        update(std::move(response.object));
    } else if (auto handler = pending_.extract(response.request_id)) {
        handler.mapped()(std::move(response.object));
    }
}

void RequestManager::clear() {
    pending_.clear();
}

std::string requestError(const api::Object& object, std::string_view context) {
    const auto* error = as<api::error>(&object);
    std::string result(context);
    if (!error) {
        return result + ". Получен неожиданный ответ TDLib.";
    }
    result += " (TDLib " + std::to_string(error->code_) + ").";
    const std::string_view reason = error->message_;
    if (reason == "PHONE_NUMBER_INVALID") return result + " Проверьте номер телефона.";
    if (reason == "PHONE_NUMBER_BANNED") return result + " Telegram заблокировал этот номер.";
    if (reason.ends_with("_CODE_INVALID") || reason == "CODE_INVALID") return result + " Код неверен.";
    if (reason.ends_with("_CODE_EXPIRED") || reason == "CODE_EXPIRED") return result + " Код истёк. Запросите новый.";
    if (reason == "PASSWORD_HASH_INVALID") return result + " Пароль неверен.";
    if (reason == "API_ID_INVALID") return result + " Проверьте API_ID и API_HASH в .env.";
    if (reason == "EMAIL_INVALID") return result + " Проверьте адрес электронной почты.";
    if (reason == "CHAT_WRITE_FORBIDDEN" || reason == "CHAT_SEND_PLAIN_FORBIDDEN") {
        return result + " В этом чате вам недоступна отправка текста.";
    }
    if (reason == "USER_IS_BLOCKED" || reason == "YOU_BLOCKED_USER") {
        return result + " Отправка недоступна из-за блокировки пользователя.";
    }
    if (reason == "MESSAGE_TOO_LONG") return result + " Сократите текст сообщения.";
    if (error->code_ == 429) return result + " Telegram ограничил частоту запросов. Повторите позже.";
    if (error->code_ == 403) return result + " Telegram запретил эту операцию.";
    return result;
}
