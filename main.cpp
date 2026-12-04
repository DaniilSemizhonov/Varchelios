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

#include "Env.h"
/**
 * @brief Клиент для взаимодействия с Telegram API.
 *
 * Отвечает за авторизацию, получение чатов
 * и отправку сообщений через TDLib.
 */

namespace api = td::td_api;


class TelegramClient {
    td::ClientManager manager;
    td::ClientManager::ClientId client_id = manager.create_client_id();
    public:
        void start() {
            auto request = api::make_object<api::getOption>("version");

            manager.send(client_id, 1, std::move(request));
            while (true) {
                auto response = manager.receive(10);
                if (response.object != nullptr) {
                    //std::cout << api::to_string(*response.object) << std::endl;
                    // std::cout << "id " << response.object->get_id() << std::endl;
                    if (response.object->get_id() == api::updateAuthorizationState::ID) {
                        std::cout << "Состояние авторизации изменилось" << std::endl;
                        auto update = static_cast<api::updateAuthorizationState*>(response.object.get());
                        auto state_id = update->authorization_state_->get_id();
                        if (state_id == api::authorizationStateWaitTdlibParameters::ID) {
                            std::cout << "нужны параметры TDLib" << std::endl;
                            auto env = loadEnv();

                            int api_id = std::stoi(env.at("API_ID"));
                            std::string api_hash = env.at("API_HASH");
                            auto parameters = api::make_object<api::setTdlibParameters>();
                            parameters->api_id_ = api_id;

                            parameters->api_hash_ = api_hash;
                            parameters->database_directory_ = 'tdlib';
                            parameters->use_message_database_ = true;
                            parameters->files_directory_ = 'tdlib';
                            parameters->system_language_code_ = 'en';
                            parameters->device_model_ = "Desktop";
                            parameters->application_version_ = "1.0";

                            manager.send(client_id, 2, std::move(parameters));
                        }
                        else if (state_id == api::authorizationStateWaitPhoneNumber::ID) {
                            std::cout << "NNNNEEEEEEDDDD PHONE" << std::endl;
                            std::cout << "Введите номер телефона в международном формате, например +7..." << std::endl;
                            std::string phone_number;
                            std::getline(std::cin, phone_number);

                            auto set_phone_number = api::make_object<api::setAuthenticationPhoneNumber>(phone_number, nullptr);
                            manager.send(client_id, 3, std::move(set_phone_number));
                        }
                        else if (state_id == api::authorizationStateWaitCode::ID) {
                            std::cout << "Введите код подтверждения " << std::endl;
                        }

                    }
                }
            }
        }

};

int main() {
    td::ClientManager::execute(api::make_object< api::setLogVerbosityLevel>(0)); // ЛОГИ
    TelegramClient client;
    client.start();
}