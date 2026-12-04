#include "services/MessageService.h"

#include <algorithm>

namespace {
constexpr int pageSize = 20;
constexpr std::size_t maxInFlightSends = 20;
constexpr std::size_t maxTrackedLive = 100;

std::string messageText(const api::MessageContent* content) {
    if (const auto* body = as<api::messageText>(content); body && body->text_) {
        return body->text_->text_;
    }
    const auto caption = [](std::string label, const auto& text) {
        if (text && !text->text_.empty()) label += " " + text->text_;
        return label;
    };
    if (const auto* item = as<api::messagePhoto>(content)) return caption("[Фото]", item->caption_);
    if (const auto* item = as<api::messageVideo>(content)) return caption("[Видео]", item->caption_);
    if (const auto* item = as<api::messageDocument>(content)) return caption("[Файл]", item->caption_);
    if (const auto* item = as<api::messageAnimation>(content)) return caption("[Анимация]", item->caption_);
    if (const auto* item = as<api::messageAudio>(content)) return caption("[Аудио]", item->caption_);
    if (as<api::messageVoiceNote>(content)) return "[Голосовое сообщение]";
    if (as<api::messageSticker>(content)) return "[Стикер]";
    return "[Служебное сообщение или вложение]";
}
}

MessageService::MessageService(RequestManager& requests, const ChatService& chats, Notice notice,
                               History history, Incoming incoming)
    : requests_(requests), chats_(chats), notice_(std::move(notice)), history_(std::move(history)),
      incoming_(std::move(incoming)) {}

void MessageService::open(TelegramId id) {
    close();
    active_ = id;
    requests_.send(api::make_object<api::openChat>(id),
                   [this, generation = generation_](RequestManager::Object reply) {
        if (generation == generation_ && !as<api::ok>(reply.get())) {
            notice_(requestError(*reply, "Не удалось открыть чат"));
        }
    });
    refresh();
}

void MessageService::close() {
    if (active_ != 0) requests_.send(api::make_object<api::closeChat>(active_));
    active_ = oldest_ = 0;
    atEnd_ = fetching_ = false;
    shownDuringPage_.clear();
    ++generation_;
}

void MessageService::more() {
    if (oldest_ == 0 || atEnd_) {
        if (!fetching_) notice_(atEnd_ ? "Более ранних сообщений нет." : "Сначала обновите историю.");
        return;
    }
    beginPage(true);
}

void MessageService::refresh() {
    beginPage(false);
}

void MessageService::beginPage(bool older) {
    if (active_ == 0) return;
    if (fetching_) {
        notice_("История уже загружается.");
        return;
    }
    fetching_ = true;
    fetch({{}, older ? oldest_ : 0, older});
}

void MessageService::fetch(Page page) {
    auto request = api::make_object<api::getChatHistory>(
        active_, page.cursor, 0,
        pageSize - static_cast<int>(page.messages.size()) + (page.cursor == 0 ? 0 : 1), false);
    requests_.send(std::move(request),
                   [this, page = std::move(page), generation = generation_](RequestManager::Object reply) mutable {
        if (generation != generation_) return;
        const auto* batch = as<api::messages>(reply.get());
        if (!batch) {
            notice_(requestError(*reply, "Не удалось загрузить историю"));
            if (page.messages.empty()) {
                fetching_ = false;
                shownDuringPage_.clear();
                return;
            }
            finish(std::move(page), false);
            return;
        }

        // TDLib может вернуть меньше запрошенного. Двигаем курсор строго к старым ID.
        const auto previous = page.cursor;
        for (const auto& message : batch->messages_) {
            if (message && (page.cursor == 0 || message->id_ < page.cursor)) {
                page.cursor = message->id_;
                page.messages.push_back(describe(*message));
                if (page.messages.size() == pageSize) break;
            }
        }
        if (page.messages.size() == pageSize || page.cursor == previous) {
            const bool atEnd = page.cursor == previous;
            finish(std::move(page), atEnd);
        } else {
            fetch(std::move(page));
        }
    });
}

void MessageService::finish(Page page, bool atEnd) {
    fetching_ = false;
    atEnd_ = atEnd;
    if (!page.messages.empty() || !page.older) oldest_ = page.cursor;
    std::vector<TelegramId> viewed;
    for (const auto& message : page.messages) {
        viewed.push_back(message.id);
    }
    std::ranges::reverse(page.messages);
    // Сообщения, показанные сразу при получении, не повторяются в ответе истории.
    std::erase_if(page.messages, [this](const MessageView& message) {
        return std::ranges::find(shownDuringPage_, message.id) != shownDuringPage_.end();
    });
    shownDuringPage_.clear();
    view(std::move(viewed));
    history_(std::move(page.messages), page.older, atEnd);
}

void MessageService::view(std::vector<TelegramId> ids) {
    if (!ids.empty()) {
        requests_.send(api::make_object<api::viewMessages>(
            active_, std::move(ids), api::make_object<api::messageSourceChatHistory>(), false));
    }
}

MessageView MessageService::describe(const api::message& message) const {
    auto delivery = MessageView::Delivery::Sent;
    if (message.sending_state_) {
        delivery = as<api::messageSendingStateFailed>(message.sending_state_.get())
            ? MessageView::Delivery::Failed : MessageView::Delivery::Pending;
    }
    return {message.id_, message.chat_id_, message.date_,
            message.is_outgoing_ ? "Вы" : chats_.sender(message.sender_id_.get()),
            messageText(message.content_.get()), delivery};
}

void MessageService::sendText(const std::string& text) {
    if (active_ == 0 || text.empty()) return;
    if (sending_ >= maxInFlightSends) {
        notice_("Слишком много запросов на отправку. Дождитесь ответа.");
        return;
    }
    auto content = api::make_object<api::inputMessageText>(
        api::make_object<api::formattedText>(text, api::array<api::object_ptr<api::textEntity>>{}),
        nullptr, false);
    auto request = api::make_object<api::sendMessage>();
    request->chat_id_ = active_;
    request->input_message_content_ = std::move(content);
    ++sending_;
    requests_.send(std::move(request), [this](RequestManager::Object reply) {
        --sending_;
        const auto* message = as<api::message>(reply.get());
        if (!message) {
            notice_(requestError(*reply, "Не удалось отправить сообщение"));
        } else if (const auto* failed = as<api::messageSendingStateFailed>(message->sending_state_.get())) {
            notice_(failed->error_ ? requestError(*failed->error_, "Сообщение не отправлено")
                                   : "Сообщение не отправлено.");
        } else if (!message->sending_state_) {
            deliver(*message);
            notice_("Сообщение отправлено.");
        } else {
            notice_("Сообщение передано TDLib. Ожидается подтверждение.");
        }
    });
}

void MessageService::deliver(const api::message& message) {
    if (message.chat_id_ == active_) {
        if (fetching_ && shownDuringPage_.size() < maxTrackedLive) {
            shownDuringPage_.push_back(message.id_);
        }
        if (!message.is_outgoing_) view({message.id_});
        incoming_(describe(message));
    } else if (!message.is_outgoing_) {
        notice_("Новое сообщение в чате «" + chats_.title(message.chat_id_) + "».");
    }
}

void MessageService::update(const api::Object& event) {
    if (const auto* item = as<api::updateNewMessage>(&event)) {
        if (item->message_ && !item->message_->sending_state_) deliver(*item->message_);
    } else if (const auto* item = as<api::updateMessageSendSucceeded>(&event)) {
        if (item->message_) {
            deliver(*item->message_);
            notice_("Сообщение отправлено в чат «" + chats_.title(item->message_->chat_id_) + "».");
        }
    } else if (const auto* item = as<api::updateMessageSendFailed>(&event)) {
        if (item->error_) {
            notice_(requestError(*item->error_, "Сообщение не отправлено"));
        } else {
            notice_("Сообщение не отправлено.");
        }
    }
}
