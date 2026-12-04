#include <td/telegram/Client.h>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

/**
 * @brief Клиент для взаимодействия с Telegram API.
 *
 * Отвечает за авторизацию, получение чатов
 * и отправку сообщений через TDLib.
 */

namespace api = td::td_api;

auto request = api::make_object<api::getOption>("version");

class TelegramClient {
    td::ClientManager manager;
    auto client_id = manager.create_client_id();

};