#include "core/AuthorizationManager.h"

namespace {
std::string utf8Path(const std::filesystem::path& path) {
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}
}

AuthorizationManager::AuthorizationManager(RequestManager& requests, Config config,
                                           Observer observer, Notice notice)
    : requests_(requests), config_(std::move(config)), observer_(std::move(observer)),
      notice_(std::move(notice)) {}

void AuthorizationManager::publish(AuthStage stage, std::string detail) {
    ++generation_;
    view_ = {stage, std::move(detail), false};
    observer_(view_);
}

void AuthorizationManager::update(const api::AuthorizationState& state) {
    switch (state.get_id()) {
    case api::authorizationStateWaitTdlibParameters::ID: {
        publish(AuthStage::Waiting);
        auto parameters = api::make_object<api::setTdlibParameters>();
        parameters->api_id_ = config_.apiId;
        parameters->api_hash_ = config_.apiHash;
        parameters->database_directory_ = utf8Path(config_.databaseDirectory);
        parameters->files_directory_ = utf8Path(config_.filesDirectory);
        parameters->use_message_database_ = true;
        parameters->use_secret_chats_ = true;
        parameters->system_language_code_ = "ru";
        parameters->device_model_ = "Varchelios Desktop";
        parameters->application_version_ = "1.0";
        send(std::move(parameters));
        break;
    }
    case api::authorizationStateWaitPhoneNumber::ID:
        publish(AuthStage::Phone);
        break;
    case api::authorizationStateWaitCode::ID:
        publish(AuthStage::Code);
        break;
    case api::authorizationStateWaitPassword::ID:
        publish(AuthStage::Password);
        break;
    case api::authorizationStateWaitEmailAddress::ID:
        publish(AuthStage::Email);
        break;
    case api::authorizationStateWaitEmailCode::ID:
        publish(AuthStage::EmailCode);
        break;
    case api::authorizationStateWaitOtherDeviceConfirmation::ID:
        publish(AuthStage::ConfirmDevice,
                static_cast<const api::authorizationStateWaitOtherDeviceConfirmation&>(state).link_);
        break;
    case api::authorizationStateWaitRegistration::ID: {
        const auto& registration = static_cast<const api::authorizationStateWaitRegistration&>(state);
        const auto& terms = registration.terms_of_service_;
        std::string detail = terms && terms->text_ ? terms->text_->text_ : "";
        if (terms && terms->min_user_age_ > 0) {
            detail += "\nМинимальный возраст: " + std::to_string(terms->min_user_age_) + ".";
        }
        publish(AuthStage::Registration, std::move(detail));
        break;
    }
    case api::authorizationStateWaitPremiumPurchase::ID:
        publish(AuthStage::Premium);
        break;
    case api::authorizationStateReady::ID:
        publish(AuthStage::Ready);
        break;
    case api::authorizationStateLoggingOut::ID:
    case api::authorizationStateClosing::ID:
        publish(AuthStage::Closing);
        break;
    case api::authorizationStateClosed::ID:
        publish(AuthStage::Closed);
        break;
    default:
        publish(AuthStage::Unsupported);
        break;
    }
}

void AuthorizationManager::send(api::object_ptr<api::Function> request) {
    if (view_.busy) {
        return;
    }
    view_.busy = true;
    const auto generation = generation_;
    requests_.send(std::move(request), [this, generation](RequestManager::Object reply) {
        if (generation != generation_) {
            return;
        }
        view_.busy = false;
        if (!as<api::ok>(reply.get())) {
            notice_(requestError(*reply, "Не удалось выполнить шаг авторизации"));
            if (view_.stage == AuthStage::Waiting) {
                publish(AuthStage::Unsupported, "Проверьте .env, путь к базе и доступ к ней.");
                return;
            }
        }
        observer_(view_);
    });
}

void AuthorizationManager::submit(const std::string& value) {
    if (value.empty()) {
        notice_("Введите значение для текущего шага.");
        return;
    }
    switch (view_.stage) {
    case AuthStage::Phone:
        send(api::make_object<api::setAuthenticationPhoneNumber>(value, nullptr));
        break;
    case AuthStage::Code:
        send(api::make_object<api::checkAuthenticationCode>(value));
        break;
    case AuthStage::Password:
        send(api::make_object<api::checkAuthenticationPassword>(value));
        break;
    case AuthStage::Email:
        send(api::make_object<api::setAuthenticationEmailAddress>(value));
        break;
    case AuthStage::EmailCode:
        send(api::make_object<api::checkAuthenticationEmailCode>(
            api::make_object<api::emailAddressAuthenticationCode>(value)));
        break;
    default:
        break;
    }
}

void AuthorizationManager::resend() {
    if (view_.stage == AuthStage::Code) {
        send(api::make_object<api::resendAuthenticationCode>(nullptr));
    }
}

void AuthorizationManager::registerAccount(const std::string& firstName, const std::string& lastName) {
    if (view_.stage == AuthStage::Registration && !firstName.empty()) {
        send(api::make_object<api::registerUser>(firstName, lastName, false));
    }
}

const AuthView& AuthorizationManager::view() const {
    return view_;
}
