#include "services/ChatService.h"

#include <algorithm>
#include <tuple>
#include <unordered_set>

namespace {
std::string fullName(const api::user& user) {
    std::string name = user.first_name_;
    if (!user.last_name_.empty()) {
        if (!name.empty()) name += ' ';
        name += user.last_name_;
    }
    return name.empty() ? "Пользователь " + std::to_string(user.id_) : name;
}
}

ChatService::ChatService(RequestManager& requests) : requests_(requests) {}

void ChatService::updatePosition(TelegramId id, const api::chatPosition* position) {
    if (position && as<api::chatListMain>(position->list_.get())) {
        if (auto chat = chats_.find(id); chat != chats_.end()) {
            chat->second.order = position->order_;
        }
    }
}

void ChatService::readPositions(TelegramId id,
                                const api::array<api::object_ptr<api::chatPosition>>& positions) {
    if (auto chat = chats_.find(id); chat != chats_.end()) {
        chat->second.order = 0;
        for (const auto& position : positions) {
            updatePosition(id, position.get());
        }
    }
}

void ChatService::store(const api::chat& chat) {
    chats_[chat.id_] = {chat.id_, chat.title_, chat.unread_count_, 0};
    readPositions(chat.id_, chat.positions_);
    if (const auto* type = as<api::chatTypePrivate>(chat.type_.get());
        type && self_ != 0 && type->user_id_ == self_) {
        chats_.at(chat.id_).title = "Избранное";
    }
}

void ChatService::update(const api::Object& event) {
    if (const auto* item = as<api::updateNewChat>(&event)) {
        if (item->chat_) store(*item->chat_);
    } else if (const auto* item = as<api::updateChatPosition>(&event)) {
        updatePosition(item->chat_id_, item->position_.get());
    } else if (const auto* item = as<api::updateChatLastMessage>(&event)) {
        readPositions(item->chat_id_, item->positions_);
    } else if (const auto* item = as<api::updateChatDraftMessage>(&event)) {
        readPositions(item->chat_id_, item->positions_);
    } else if (const auto* item = as<api::updateChatTitle>(&event)) {
        if (auto chat = chats_.find(item->chat_id_); chat != chats_.end()) {
            chat->second.title = item->chat_id_ == self_ ? "Избранное" : item->title_;
        }
    } else if (const auto* item = as<api::updateChatReadInbox>(&event)) {
        if (auto chat = chats_.find(item->chat_id_); chat != chats_.end()) {
            chat->second.unread = item->unread_count_;
        }
    } else if (const auto* item = as<api::updateUser>(&event)) {
        if (item->user_) users_[item->user_->id_] = fullName(*item->user_);
    } else if (const auto* item = as<api::updateOption>(&event); item && item->name_ == "my_id") {
        if (const auto* id = as<api::optionValueInteger>(item->value_.get())) {
            self_ = id->value_;
            if (auto chat = chats_.find(self_); chat != chats_.end()) {
                chat->second.title = "Избранное";
            }
        }
    }
}

std::vector<ChatSummary> ChatService::mainList() const {
    std::vector<ChatSummary> result;
    for (const auto& [id, chat] : chats_) {
        if (chat.order != 0) result.push_back(chat);
    }
    std::ranges::sort(result, [](const auto& left, const auto& right) {
        return std::tie(left.order, left.id) > std::tie(right.order, right.id);
    });
    return result;
}

void ChatService::loadMain(ListHandler handler) {
    if (mainComplete_) {
        handler(mainList(), {});
        return;
    }
    requests_.send(api::make_object<api::loadChats>(api::make_object<api::chatListMain>(), 50),
                   [this, handler = std::move(handler)](RequestManager::Object reply) {
        const auto* error = as<api::error>(reply.get());
        if (error && error->code_ == 404) mainComplete_ = true;
        handler(mainList(), mainComplete_ || as<api::ok>(reply.get())
            ? std::string{} : requestError(*reply, "Не удалось загрузить список чатов"));
    });
}

void ChatService::search(const std::string& query, ListHandler handler) {
    requests_.send(api::make_object<api::searchChats>(query, nullptr, 50),
                   [this, query, handler = std::move(handler)](RequestManager::Object local) {
        std::vector<TelegramId> localIds;
        if (const auto* matches = as<api::chats>(local.get())) localIds = matches->chat_ids_;
        const bool localOk = as<api::chats>(local.get()) != nullptr;
        requests_.send(api::make_object<api::searchChatsOnServer>(query, nullptr, 50),
                       [this, localIds = std::move(localIds), localOk,
                        handler = std::move(handler)](RequestManager::Object remote) mutable {
            if (const auto* matches = as<api::chats>(remote.get())) {
                localIds.insert(localIds.end(), matches->chat_ids_.begin(), matches->chat_ids_.end());
            }
            std::vector<ChatSummary> result;
            std::unordered_set<TelegramId> seen;
            for (const auto id : localIds) {
                if (auto chat = chats_.find(id); chat != chats_.end() && seen.insert(id).second) {
                    result.push_back(chat->second);
                }
            }
            auto error = as<api::chats>(remote.get()) ? std::string{} : requestError(
                *remote, localOk ? "Серверный поиск недоступен. Показаны локальные результаты"
                                 : "Не удалось найти чаты");
            handler(std::move(result), std::move(error));
        });
    });
}

void ChatService::getMe(std::function<void(const api::user*, std::string)> handler) {
    requests_.send(api::make_object<api::getMe>(),
                   [this, handler = std::move(handler)](RequestManager::Object reply) {
        if (const auto* user = as<api::user>(reply.get())) {
            self_ = user->id_;
            handler(user, {});
        } else {
            handler(nullptr, requestError(*reply, "Не удалось получить данные аккаунта"));
        }
    });
}

void ChatService::saved(ChatHandler handler) {
    getMe([this, handler = std::move(handler)](const api::user* user, std::string error) {
        if (!user) {
            handler({}, std::move(error));
            return;
        }
        requests_.send(api::make_object<api::createPrivateChat>(user->id_, false),
                       [this, handler](RequestManager::Object reply) {
            const auto* chat = as<api::chat>(reply.get());
            if (!chat) {
                handler({}, requestError(*reply, "Не удалось открыть Избранное"));
                return;
            }
            store(*chat);
            handler(chats_.at(chat->id_), {});
        });
    });
}

void ChatService::account(AccountHandler handler) {
    getMe([handler = std::move(handler)](const api::user* user, std::string error) {
        if (!user) {
            handler({}, std::move(error));
            return;
        }
        std::string info = fullName(*user);
        if (user->usernames_ && !user->usernames_->active_usernames_.empty()) {
            info += " @" + user->usernames_->active_usernames_.front();
        }
        handler(info + " (ID " + std::to_string(user->id_) + ")", {});
    });
}

std::string ChatService::title(TelegramId id) const {
    const auto chat = chats_.find(id);
    return chat == chats_.end() || chat->second.title.empty()
        ? "Чат " + std::to_string(id) : chat->second.title;
}

std::string ChatService::sender(const api::MessageSender* source) const {
    if (const auto* user = as<api::messageSenderUser>(source)) {
        const auto found = users_.find(user->user_id_);
        return found == users_.end() ? "Пользователь " + std::to_string(user->user_id_) : found->second;
    }
    if (const auto* chat = as<api::messageSenderChat>(source)) return title(chat->chat_id_);
    return "Неизвестный отправитель";
}
