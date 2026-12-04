#include "core/TelegramClient.h"

TelegramClient::TelegramClient(Config config, bool debug, Events events)
    : requests_(debug),
      authorization_(requests_, std::move(config), std::move(events.authorization), events.notice),
      chats_(requests_),
      messages_(requests_, chats_, std::move(events.notice), std::move(events.history),
                std::move(events.incoming)) {}

void TelegramClient::start() {
    requests_.send(api::make_object<api::getOption>("version"));
}

void TelegramClient::step(double timeout) {
    requests_.step(timeout, [this](RequestManager::Object event) { update(*event); });
}

void TelegramClient::close() {
    if (!closing_ && !closed()) {
        closing_ = true;
        messages_.close();
        requests_.clear();
        requests_.send(api::make_object<api::close>());
    }
}

bool TelegramClient::closed() const {
    return authorization_.view().stage == AuthStage::Closed;
}

void TelegramClient::update(const api::Object& event) {
    if (const auto* state = as<api::updateAuthorizationState>(&event)) {
        if (const auto* auth = state->authorization_state_.get();
            auth && (!closing_ || as<api::authorizationStateClosing>(auth) ||
                     as<api::authorizationStateClosed>(auth))) {
            authorization_.update(*auth);
        }
        if (closed()) requests_.clear();
    } else {
        chats_.update(event);
        if (!closing_ && authorization_.view().stage == AuthStage::Ready) messages_.update(event);
    }
}
