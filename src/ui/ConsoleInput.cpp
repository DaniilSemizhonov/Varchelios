#include "ui/ConsoleInput.h"

#include <cerrno>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {
constexpr std::size_t maxLine = 32768;

#ifdef _WIN32
std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const auto length = static_cast<int>(text.size());
    const auto size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
    }
    return result;
}
#endif
}

struct ConsoleInput::State {
    std::string buffer;
    bool ended = false;
    bool discarding = false;
    bool secret = false;
#ifdef _WIN32
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD inputMode = 0;
    UINT outputCodepage = GetConsoleOutputCP();
    bool terminal = GetConsoleMode(input, &inputMode) != 0;
    std::wstring wideLine;

    void echo(const wchar_t* text, DWORD size) const {
        if (!secret) {
            DWORD written = 0;
            WriteConsoleW(output, text, size, &written, nullptr);
        }
    }

    Result readTerminal(std::string& line) {
        DWORD count = 0;
        if (!GetNumberOfConsoleInputEvents(input, &count)) return Result::End;
        while (count-- > 0) {
            INPUT_RECORD record{};
            DWORD read = 0;
            if (!ReadConsoleInputW(input, &record, 1, &read)) return Result::End;
            if (read == 0 || record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
            const auto& key = record.Event.KeyEvent;
            const wchar_t value = key.uChar.UnicodeChar;
            if (value == 0x1a || value == 0x04) return Result::End;
            if (key.wVirtualKeyCode == VK_RETURN) {
                echo(L"\r\n", 2);
                line = utf8(wideLine);
                wideLine.clear();
                const bool tooLong = discarding || line.size() > maxLine;
                discarding = false;
                return tooLong ? Result::TooLong : Result::Line;
            }
            if (discarding) continue;
            if (key.wVirtualKeyCode == VK_BACK) {
                if (!wideLine.empty()) {
                    const wchar_t erased = wideLine.back();
                    wideLine.pop_back();
                    if (erased >= 0xDC00 && erased <= 0xDFFF && !wideLine.empty() &&
                        wideLine.back() >= 0xD800 && wideLine.back() <= 0xDBFF) {
                        wideLine.pop_back();
                    }
                    echo(L"\b \b", 3);
                }
            } else if (value >= L' ') {
                wideLine.push_back(value);
                if (wideLine.size() > maxLine) {
                    discarding = true;
                } else if (value >= 0xDC00 && value <= 0xDFFF && wideLine.size() >= 2 &&
                           wideLine[wideLine.size() - 2] >= 0xD800 && wideLine[wideLine.size() - 2] <= 0xDBFF) {
                    echo(wideLine.data() + wideLine.size() - 2, 2);
                } else if (value < 0xD800 || value > 0xDBFF) {
                    echo(&value, 1);
                }
            }
        }
        return Result::Pending;
    }
#else
    termios original{};
    bool terminal = tcgetattr(STDIN_FILENO, &original) == 0;

    static bool setMode(const termios& mode) {
        int result;
        do {
            result = tcsetattr(STDIN_FILENO, TCSANOW, &mode);
        } while (result == -1 && errno == EINTR);
        return result == 0;
    }
#endif

    void readAvailable() {
        char chunk[4096];
#ifdef _WIN32
        DWORD limit = sizeof(chunk);
        if (GetFileType(input) == FILE_TYPE_PIPE) {
            DWORD available = 0;
            if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) {
                ended = true;
                return;
            }
            if (available == 0) return;
            if (available < limit) limit = available;
        }
        DWORD count = 0;
        if (!ReadFile(input, chunk, limit, &count, nullptr) || count == 0) {
            ended = true;
            return;
        }
#else
        pollfd input{STDIN_FILENO, POLLIN, 0};
        const int ready = poll(&input, 1, 0);
        if (ready == 0 || (ready < 0 && errno == EINTR)) return;
        if (ready < 0 || (input.revents & POLLNVAL)) {
            ended = true;
            return;
        }
        const auto count = read(STDIN_FILENO, chunk, sizeof(chunk));
        if (count < 0 && (errno == EINTR || errno == EAGAIN)) return;
        if (count <= 0) {
            ended = true;
            return;
        }
#endif
        buffer.append(chunk, count);
    }
};

ConsoleInput::ConsoleInput() : state_(std::make_unique<State>()) {
#ifdef _WIN32
    if (state_->outputCodepage != 0) SetConsoleOutputCP(CP_UTF8);
#endif
}

ConsoleInput::~ConsoleInput() {
    setSecret(false);
#ifdef _WIN32
    if (state_->outputCodepage != 0) SetConsoleOutputCP(state_->outputCodepage);
#endif
}

void ConsoleInput::setSecret(bool secret) {
    if (secret == state_->secret) return;
#ifdef _WIN32
    state_->secret = secret;
#else
    if (state_->terminal) {
        auto mode = state_->original;
        if (secret) mode.c_lflag &= ~static_cast<tcflag_t>(ECHO | ECHONL);
        if (!State::setMode(mode)) return;
    }
    state_->secret = secret;
#endif
}

ConsoleInput::Result ConsoleInput::next(std::string& line) {
#ifdef _WIN32
    if (state_->terminal) return state_->readTerminal(line);
#endif
    auto& buffer = state_->buffer;
    if (!state_->ended && buffer.find('\n') == std::string::npos) {
        state_->readAvailable();
    }

    const auto end = buffer.find('\n');
    if (end != std::string::npos || (state_->ended && !buffer.empty())) {
        const auto length = end == std::string::npos ? buffer.size() : end;
        const bool tooLong = state_->discarding || length > maxLine;
        if (!tooLong) {
            line = buffer.substr(0, length);
            if (!line.empty() && line.back() == '\r') line.pop_back();
        }
        buffer.erase(0, end == std::string::npos ? length : length + 1);
        state_->discarding = false;
        return tooLong ? Result::TooLong : Result::Line;
    }
    if (buffer.size() > maxLine) {
        state_->discarding = true;
        buffer.clear();
    }
    if (state_->ended && state_->discarding) {
        state_->discarding = false;
        return Result::TooLong;
    }
    return state_->ended ? Result::End : Result::Pending;
}
