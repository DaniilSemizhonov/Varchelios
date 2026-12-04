#include "config/Config.h"
#include "core/AuthorizationManager.h"
#include "services/ChatService.h"
#include "services/MessageService.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace std::chrono_literals;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class TempDirectory {
public:
    TempDirectory() {
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("varchelios-tests-" + std::to_string(id));
        if (!fs::create_directory(path)) throw std::runtime_error("Не удалось создать временный каталог.");
    }

    ~TempDirectory() {
        std::error_code error;
        fs::remove_all(path, error);
    }

    fs::path path;
};

void testConfig() {
    TempDirectory temp;
    const auto env = temp.path / ".env";
    constexpr auto hash = "0123456789abcdef0123456789ABCDEF";
    const auto writeConfig = [&env](std::string_view id, std::string_view extra = {}) {
        std::ofstream file(env, std::ios::binary);
        file << "# example\r\nAPI_ID = " << id << "\r\nAPI_HASH = \"" << hash << "\"\r\n" << extra;
    };
    writeConfig("1234");
    auto config = Config::load(env);
    require(config.apiId == 1234 && config.apiHash == hash, "Неверно прочитаны значения .env.");
    require(config.databaseDirectory == temp.path / "tdlib", "Неверный каталог по умолчанию.");

    fs::create_directory(temp.path / "b");
    std::ofstream(temp.path / "b" / "td.binlog").put('x');
    require(Config::load(env).databaseDirectory == temp.path / "b", "Старая база не обнаружена.");
    fs::create_directory(temp.path / "tdlib");
    std::ofstream(temp.path / "tdlib" / "td.binlog").put('x');
    require(Config::load(env).databaseDirectory == temp.path / "tdlib", "Новая база должна иметь приоритет.");

    writeConfig("1234", "TDLIB_DATABASE_DIR=custom\nTDLIB_FILES_DIR=media\n");
    config = Config::load(env);
    require(config.databaseDirectory == temp.path / "custom" &&
            config.filesDirectory == temp.path / "media", "Не разрешились относительные пути.");

    const auto invalid = [&](std::string_view key) {
        try {
            Config::load(env);
        } catch (const std::runtime_error& error) {
            return std::string_view(error.what()).find(key) != std::string_view::npos;
        }
        return false;
    };
    writeConfig("12x");
    require(invalid("API_ID"), "Неверный API_ID принят.");
    std::ofstream(env) << "API_ID=1234\nAPI_HASH=short\n";
    require(invalid("API_HASH"), "Неверный API_HASH принят.");
}

void testChats() {
    RequestManager requests(false);
    ChatService service(requests);
    const auto add = [&service](TelegramId id, std::int64_t order, bool archive) {
        auto chat = api::make_object<api::chat>();
        chat->id_ = id;
        chat->title_ = "Чат 🤖";
        chat->unread_count_ = 5;
        auto position = api::make_object<api::chatPosition>();
        if (archive) position->list_ = api::make_object<api::chatListArchive>();
        else position->list_ = api::make_object<api::chatListMain>();
        position->order_ = order;
        chat->positions_.push_back(std::move(position));
        service.update(api::updateNewChat(std::move(chat)));
    };

    add(1, 200, false);
    add(2, 200, false);
    add(3, 300, true);
    add(4, 100, false);
    service.update(api::updateChatReadInbox(1, 0, 2));
    auto chats = service.mainList();
    require(chats.size() == 3 && chats[0].id == 2 && chats[1].id == 1 && chats[2].id == 4,
            "Нарушена сортировка по (order, id) или исключение архива.");
    require(chats[1].unread == 2 && chats[1].title == "Чат 🤖", "Потерян счётчик или UTF-8.");

    auto position = api::make_object<api::chatPosition>();
    position->list_ = api::make_object<api::chatListMain>();
    position->order_ = 0;
    service.update(api::updateChatPosition(1, std::move(position)));
    service.update(api::updateChatTitle(4, "Новое имя"));
    require(service.mainList().size() == 2 && service.title(4) == "Новое имя",
            "Не применились новые позиция и заголовок.");
}

void testAuthorizationViews() {
    RequestManager requests(false);
    std::vector<AuthStage> stages;
    Config config{};
    AuthorizationManager auth(requests, std::move(config), [&](const AuthView& view) {
        stages.push_back(view.stage);
    }, [](std::string) {});
    auth.update(api::authorizationStateWaitPhoneNumber());
    auth.update(api::authorizationStateWaitCode());
    auth.update(api::authorizationStateWaitEmailAddress());
    auth.update(api::authorizationStateWaitEmailCode());
    auth.update(api::authorizationStateWaitPassword());
    auth.update(api::authorizationStateReady());
    auth.update(api::authorizationStateClosing());
    auth.update(api::authorizationStateClosed());
    require(stages == std::vector{AuthStage::Phone, AuthStage::Code, AuthStage::Email,
                                  AuthStage::EmailCode, AuthStage::Password, AuthStage::Ready,
                                  AuthStage::Closing, AuthStage::Closed}, "Неверный переход авторизации.");
    const auto safe = requestError(api::error(400, "PASSWORD_HASH_INVALID"), "Вход");
    require(safe.find("Пароль неверен") != std::string::npos, "Нет понятного сообщения о пароле.");
    const auto secret = requestError(api::error(400, "secret-test-payload"), "Вход");
    require(secret.find("secret-test-payload") == std::string::npos, "В ответ попала строка ошибки TDLib.");
}

void testMessageEvents() {
    RequestManager requests(false);
    ChatService chats(requests);
    auto chat = api::make_object<api::chat>();
    chat->id_ = 17;
    chat->title_ = "Чат";
    chats.update(api::updateNewChat(std::move(chat)));
    std::vector<std::string> notices;
    MessageService messages(requests, chats,
        [&](std::string notice) { notices.push_back(std::move(notice)); },
        [](std::vector<MessageView>, bool, bool) {},
        [](MessageView) {});
    auto incoming = api::make_object<api::message>();
    incoming->chat_id_ = 17;
    messages.update(api::updateNewMessage(std::move(incoming)));

    auto sent = api::make_object<api::message>();
    sent->chat_id_ = 17;
    sent->is_outgoing_ = true;
    messages.update(api::updateMessageSendSucceeded(std::move(sent), 1));
    messages.update(api::updateMessageSendFailed(nullptr, 2,
        api::make_object<api::error>(403, "CHAT_WRITE_FORBIDDEN")));
    require(notices.size() == 3 &&
            notices[0].find("Новое сообщение") != std::string::npos &&
            notices[1].find("Сообщение отправлено") != std::string::npos &&
            notices[2].find("недоступна отправка") != std::string::npos,
            "Не обработано входящее сообщение или состояние отправки.");
}

void testTransport() {
    RequestManager requests(false);
    std::string version;
    bool parametersRequested = false;
    bool closed = false;
    std::size_t responses = 0;
    for (int i = 0; i < 2; ++i) {
        requests.send(api::make_object<api::getOption>("version"), [&](RequestManager::Object reply) {
            const auto* value = as<api::optionValueString>(reply.get());
            if (value) version = value->value_;
            ++responses;
        });
    }
    const auto update = [&](RequestManager::Object item) {
        if (const auto* state = as<api::updateAuthorizationState>(item.get())) {
            parametersRequested |= as<api::authorizationStateWaitTdlibParameters>(
                state->authorization_state_.get()) != nullptr;
            closed |= as<api::authorizationStateClosed>(state->authorization_state_.get()) != nullptr;
        }
    };
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while ((!parametersRequested || responses < 2) && std::chrono::steady_clock::now() < deadline) {
        requests.step(0.1, update);
    }
    require(parametersRequested && responses == 2 && !version.empty(), "Не получены ответы TDLib.");
    // Закрываем до setTdlibParameters. База и подключение к аккаунту не понадобились.
    requests.send(api::make_object<api::close>());
    deadline = std::chrono::steady_clock::now() + 5s;
    while (!closed && std::chrono::steady_clock::now() < deadline) {
        requests.step(0.1, update);
    }
    require(closed, "TDLib не перешла в Closed.");
}
}

int main() {
    try {
        testConfig();
        testChats();
        testAuthorizationViews();
        testMessageEvents();
        testTransport();
        std::cout << "Проверки компонентов пройдены.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
