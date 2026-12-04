#include "ui/ConsoleUI.h"

#include <filesystem>
#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    bool debug = false;
    std::filesystem::path envFile = ".env";
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--help") {
            std::cout << "Varchelios [--debug] [--env путь/к/.env]\n";
            return 0;
        }
        if (argument == "--debug") {
            debug = true;
        } else if (argument == "--env" && i + 1 < argc) {
            envFile = argv[++i];
        } else {
            std::cerr << "Неизвестный или неполный аргумент. Используйте --help.\n";
            return 2;
        }
    }

    try {
        ConsoleUI console(Config::load(envFile), debug);
        return console.run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
