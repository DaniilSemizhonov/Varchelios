#include "ui/ConsoleUI.h"
#include "config/Env.h"

#include <charconv>
#include <ctime>
#include <iomanip>
#include <iostream>

namespace {
// Имена и сообщения могут содержать управляющие символы терминала.
std::string printable(std::string_view text, bool multiline = false) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto value = static_cast<unsigned char>(text[i]);
        if (value == 0xC2 && i + 1 < text.size()) {
            const auto next = static_cast<unsigned char>(text[i + 1]);
            if (next >= 0x80 && next <= 0x9F) {
                ++i;
                continue;
            }
        }
        if (value == '\n' && multiline) {
            result += "\n    ";
        } else if (value == '\n' || value == '\r' || value == '\t') {
            result += ' ';
        } else if (value >= 0x20 && value != 0x7F) {
            result += text[i];
        }
    }
    return result;
}

bool secretStage(AuthStage stage) {
    return stage == AuthStage::Code || stage == AuthStage::EmailCode || stage == AuthStage::Password;
}

std::string_view authPrompt(AuthStage stage) {
    switch (stage) {
    case AuthStage::Phone: return "Номер телефона в международном формате";
    case AuthStage::Code: return "Код из Telegram (/resend для нового кода)";
    case AuthStage::Password: return "Пароль двухфакторной аутентификации";
    case AuthStage::Email: return "Адрес электронной почты";
    case AuthStage::EmailCode: return "Код из письма";
    case AuthStage::Registration: return "/accept Имя | Фамилия, чтобы принять условия и зарегистрироваться";
    default: return {};
    }
}
}

ConsoleUI::ConsoleUI(Config config, bool debug)
    : client_(std::move(config), debug, {
        [this](const AuthView& auth) { authChanged(auth); },
        [this](std::string text) { notice(text); },
        [this](std::vector<MessageView> messages, bool older, bool atEnd) {
            onHistory(std::move(messages), older, atEnd);
        },
        [this](MessageView message) {
            std::cout << '\n';
            printMessage(message);
            needsPrompt_ = true;
        }
    }) {}

int ConsoleUI::run() {
    std::cout << "==============================\n"
                 "          VARCHELIOS\n"
                 "==============================\n" << std::flush;
    client_.start();
    while (!client_.closed()) {
        // receive ждёт в TDLib, а чтение терминала выполняется только при наличии данных.
        client_.step(0.08);
        if (leaving_ || client_.closed()) continue;

        if (needsPrompt_) prompt();
        std::string line;
        switch (input_.next(line)) {
        case ConsoleInput::Result::Line:
            if (secretStage(stage_)) std::cout << '\n';
            command(line);
            break;
        case ConsoleInput::Result::End:
            exit();
            break;
        case ConsoleInput::Result::TooLong:
            notice("Слишком длинная строка.");
            break;
        case ConsoleInput::Result::Pending:
            break;
        }
    }
    input_.setSecret(false);
    return exitCode_;
}

void ConsoleUI::authChanged(const AuthView& auth) {
    const auto previous = stage_;
    stage_ = auth.stage;
    if (leaving_) return;
    input_.setSecret(secretStage(stage_));
    switch (stage_) {
    case AuthStage::Ready:
        if (!hadReady_) {
            hadReady_ = true;
            std::cout << "Авторизация выполнена.\n";
            menu();
        }
        break;
    case AuthStage::ConfirmDevice:
        notice("Подтвердите вход в Telegram на другом устройстве. Ссылка для подтверждения: " + auth.detail);
        break;
    case AuthStage::Registration:
        if (previous != stage_ && !auth.detail.empty()) notice("Условия Telegram\n" + auth.detail);
        break;
    case AuthStage::Premium:
        notice("Telegram требует покупку Premium для входа с этим номером. Используйте официальный клиент или /exit.");
        break;
    case AuthStage::Unsupported:
        notice(auth.detail.empty() ? "Этот этап входа пока не поддерживается." : auth.detail);
        exitCode_ = 1;
        exit();
        break;
    case AuthStage::Closing:
        notice("TDLib завершает работу.");
        break;
    case AuthStage::Closed:
        exitCode_ = 1;
        notice("TDLib закрыла соединение.");
        break;
    default:
        break;
    }
    needsPrompt_ = true;
}

void ConsoleUI::notice(const std::string& text) {
    if (leaving_) return;
    std::cout << '\n' << printable(text, true) << '\n' << std::flush;
    needsPrompt_ = true;
}

void ConsoleUI::printMessage(const MessageView& message) {
    const auto time = static_cast<std::time_t>(message.timestamp);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    std::cout << '[' << std::put_time(&local, "%H:%M") << "] "
              << printable(message.sender) << ": " << printable(message.text, true);
    if (message.delivery == MessageView::Delivery::Pending) std::cout << " [отправляется]";
    if (message.delivery == MessageView::Delivery::Failed) std::cout << " [не отправлено]";
    std::cout << '\n';
}

void ConsoleUI::onHistory(std::vector<MessageView> messages, bool older, bool atEnd) {
    if (leaving_ || screen_ != Screen::Chat) return;
    std::cout << (older ? "\nПредыдущие сообщения\n" : "\nПоследние сообщения\n");
    for (const auto& message : messages) printMessage(message);
    if (messages.empty()) std::cout << (older ? "Более ранних сообщений нет.\n"
                                             : "Нет дополнительных сообщений для отображения.\n");
    else if (atEnd) std::cout << "Начало истории.\n";
    needsPrompt_ = true;
}

void ConsoleUI::menu() {
    ++navigation_;
    pending_ = false;
    screen_ = Screen::Menu;
    std::cout << "\n1. Список чатов\n2. Поиск чата\n3. Избранное\n"
                 "4. Информация об аккаунте\n0. Выход\n";
    needsPrompt_ = true;
}

void ConsoleUI::showList(std::vector<ChatSummary> chats, bool searchResults) {
    screen_ = searchResults ? Screen::Results : Screen::Chats;
    numbered_ = std::move(chats);
    std::cout << (searchResults ? "\nРезультаты поиска\n" : "\nЧаты\n");
    for (std::size_t i = 0; i < numbered_.size(); ++i) {
        const auto& chat = numbered_[i];
        std::cout << i + 1 << ". " << printable(client_.chats().title(chat.id));
        if (chat.unread > 0) std::cout << " [" << chat.unread << " непрочит.]";
        std::cout << '\n';
    }
    if (numbered_.empty()) std::cout << "Чатов нет.\n";
    needsPrompt_ = true;
}

void ConsoleUI::loadList() {
    if (pending_) return;
    screen_ = Screen::Chats;
    numbered_.clear();
    pending_ = true;
    notice("Загрузка списка чатов…");
    const auto navigation = ++navigation_;
    client_.chats().loadMain([this, navigation](std::vector<ChatSummary> chats, std::string error) {
        if (leaving_ || navigation != navigation_) return;
        pending_ = false;
        if (!error.empty()) notice(error);
        showList(std::move(chats), false);
    });
}

void ConsoleUI::back() {
    ++navigation_;
    pending_ = false;
    switch (screen_) {
    case Screen::Chat:
        client_.messages().close();
        if (auto chats = client_.chats().mainList(); !chats.empty()) showList(std::move(chats), false);
        else loadList();
        break;
    case Screen::Search:
        menu();
        break;
    case Screen::Results:
        screen_ = Screen::Search;
        break;
    case Screen::Chats:
    case Screen::Menu:
        menu();
        break;
    }
}

void ConsoleUI::openChat(const ChatSummary& chat) {
    screen_ = Screen::Chat;
    std::cout << "\n======== " << printable(client_.chats().title(chat.id)) << " ========\n";
    client_.messages().open(chat.id);
}

void ConsoleUI::exit() {
    if (leaving_) return;
    leaving_ = true;
    input_.setSecret(false);
    std::cout << "\nЗакрытие TDLib и сохранение сессии…\n" << std::flush;
    client_.close();
}

void ConsoleUI::help() {
    notice("/back    — назад\n"
           "/more    — предыдущие сообщения или следующая порция чатов\n"
           "/refresh — последние сообщения или обновление списка чатов\n"
           "/help    — команды\n"
           "/exit    — сохранить сессию и выйти\n"
           "//текст  — отправить сообщение, начинающееся с /");
}

void ConsoleUI::authCommand(const std::string& line) {
    const auto entry = trim(line);
    if (const auto& auth = client_.authorization().view(); auth.busy) {
        notice("Дождитесь ответа Telegram.");
    } else if (entry == "/resend" && stage_ == AuthStage::Code) {
        client_.authorization().resend();
    } else if (stage_ == AuthStage::Registration) {
        constexpr std::string_view accept = "/accept ";
        if (!entry.starts_with(accept)) {
            notice("Для регистрации введите /accept Имя | Фамилия.");
            return;
        }
        const auto name = entry.substr(accept.size());
        const auto separator = name.find('|');
        const auto first = trim(name.substr(0, separator));
        const auto last = separator == name.npos ? std::string_view{} : trim(name.substr(separator + 1));
        if (first.empty()) notice("Для регистрации нужно указать имя.");
        else client_.authorization().registerAccount(std::string(first), std::string(last));
    } else if (stage_ == AuthStage::Phone || stage_ == AuthStage::Code || stage_ == AuthStage::Password ||
               stage_ == AuthStage::Email || stage_ == AuthStage::EmailCode) {
        if (stage_ == AuthStage::Password) {
            client_.authorization().submit(line.starts_with("//") ? line.substr(1) : line);
        } else {
            client_.authorization().submit(std::string(entry));
        }
    }
}

void ConsoleUI::command(const std::string& line) {
    const auto entry = trim(line);
    needsPrompt_ = true;
    if (entry == "/exit" || (entry == "0" && stage_ == AuthStage::Ready && screen_ == Screen::Menu)) {
        exit();
    } else if (entry == "/help") {
        help();
    } else if (stage_ != AuthStage::Ready) {
        authCommand(line);
    } else if (entry == "/back") {
        back();
    } else if (screen_ == Screen::Chat) {
        if (entry == "/more") client_.messages().more();
        else if (entry == "/refresh") client_.messages().refresh();
        else if (line.starts_with("//")) client_.messages().sendText(line.substr(1));
        else if (entry.starts_with('/')) notice("Неизвестная команда. Введите /help.");
        else if (!entry.empty()) client_.messages().sendText(line);
    } else if (pending_) {
        notice("Подождите завершения запроса или нажмите /back.");
    } else if (screen_ == Screen::Chats || screen_ == Screen::Results) {
        if (entry == "/more" && screen_ == Screen::Chats) {
            loadList();
        } else if (entry == "/refresh" && screen_ == Screen::Chats) {
            showList(client_.chats().mainList(), false);
        } else if (!entry.empty()) {
            std::size_t number = 0;
            const auto [end, error] = std::from_chars(entry.data(), entry.data() + entry.size(), number);
            if (error == std::errc{} && end == entry.data() + entry.size() &&
                number > 0 && number <= numbered_.size()) {
                openChat(numbered_[number - 1]);
            } else {
                notice("Укажите номер чата из списка.");
            }
        }
    } else if (screen_ == Screen::Search && !entry.empty()) {
        pending_ = true;
        const auto navigation = ++navigation_;
        client_.chats().search(std::string(entry), [this, navigation](std::vector<ChatSummary> chats, std::string error) {
            if (leaving_ || navigation != navigation_) return;
            pending_ = false;
            if (!error.empty()) notice(error);
            showList(std::move(chats), true);
        });
    } else if (screen_ == Screen::Menu) {
        if (entry == "1") {
            if (auto chats = client_.chats().mainList(); !chats.empty()) showList(std::move(chats), false);
            else loadList();
        } else if (entry == "2") {
            screen_ = Screen::Search;
        } else if (entry == "3" || entry == "4") {
            pending_ = true;
            const auto navigation = ++navigation_;
            if (entry == "3") {
                client_.chats().saved([this, navigation](ChatSummary chat, std::string error) {
                    if (leaving_ || navigation != navigation_) return;
                    pending_ = false;
                    if (error.empty()) openChat(chat);
                    else notice(error);
                });
            } else {
                client_.chats().account([this, navigation](std::string info, std::string error) {
                    if (leaving_ || navigation != navigation_) return;
                    pending_ = false;
                    notice(error.empty() ? info : error);
                });
            }
        } else if (!entry.empty()) {
            notice("Укажите номер пункта меню.");
        }
    }
}

void ConsoleUI::prompt() {
    needsPrompt_ = false;
    if (stage_ != AuthStage::Ready) {
        if (const auto label = authPrompt(stage_); !label.empty() && !client_.authorization().view().busy) {
            std::cout << label << ": " << std::flush;
        }
        return;
    }
    if (pending_) return;
    if (screen_ == Screen::Search) std::cout << "Название чата: ";
    else if (screen_ == Screen::Chats || screen_ == Screen::Results) std::cout << "Номер чата: ";
    else std::cout << "> ";
    std::cout << std::flush;
}
