#pragma once

#include <td/telegram/Client.h>

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace api = td::td_api;

/// @brief Сопоставляет ответы TDLib с запросами и передаёт обновления в порядке получения.
/// @note Все методы вызываются последовательно в одном потоке.
class RequestManager {
public:
    using Object = api::object_ptr<api::Object>;
    using Handler = std::function<void(Object)>;

    /// @brief Создаёт экземпляр TDLib и отключает её подробные логи.
    /// @param debug Включает диагностику по числовым идентификаторам.
    explicit RequestManager(bool debug);

    /// @brief Отправляет запрос с новым ненулевым идентификатором.
    /// @param request Запрос TDLib.
    /// @param handler Обработчик ответа, включая ошибку TDLib.
    void send(api::object_ptr<api::Function> request, Handler handler = {});

    /// @brief Обрабатывает не более одного ответа или обновления.
    /// @param timeout Максимальное время ожидания в секундах.
    /// @param update Обработчик обновлений.
    void step(double timeout, const Handler& update);

    /// @brief Отбрасывает обработчики запросов при завершении работы.
    void clear();

private:
    td::ClientManager manager_;
    td::ClientManager::ClientId clientId_;
    td::ClientManager::RequestId nextId_ = 0;
    std::unordered_map<td::ClientManager::RequestId, Handler> pending_;
    bool debug_;
};

/// @brief Возвращает безопасное описание ошибки авторизации или обычного запроса.
/// @param object Ответ TDLib.
/// @param context Описание операции.
/// @return Описание причины без содержимого ответа.
std::string requestError(const api::Object& object, std::string_view context);

/// @brief Приводит ответ к ожидаемому типу, если его идентификатор совпадает.
/// @param object Указатель, который может быть пустым.
/// @return Указатель на объект ожидаемого типа или nullptr.
template<class T, class Base>
const T* as(const Base* object) {
    return object && object->get_id() == T::ID ? static_cast<const T*>(object) : nullptr;
}
