#include "terminal.hpp"

#include <exception>
#include <iostream>

int main(int argc, char* argv[]) {
    using namespace ttt::console;
    try {
        const auto options = parseOptions(argc, argv, std::cerr);
        if (!options) {
            printUsage(std::cerr);
            return 2;
        }
        const auto features = terminalCapabilities(*options);
        if (options->help) {
            printUsage(std::cout);
            return 0;
        }
        Session game(std::cin, std::cout, features, *options);
        game.run();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Игра завершилась с ошибкой: " << error.what() << '\n';
        return 1;
    }
}
