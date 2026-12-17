#include "terminal.hpp"
#include <cstdlib>
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace ttt::console {
namespace {

// проверяет, идёт ли вывод в терминал
bool haveTerminal() {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) == 1;
#endif
}

// узнаёт ширину окна в символах
unsigned columns() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        const auto width = info.srWindow.Right - info.srWindow.Left + 1;
        if (width > 0) {
            return static_cast<unsigned>(width);
        }
    }
#else
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) {
        return size.ws_col;
    }
#endif
    return 80;
}

// проверяет поддержку ANSI и включает её на Windows
bool enableColors() {
#ifdef _WIN32
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode(output, &mode) &&
           SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    const auto* term = std::getenv("TERM");
    return term && std::string_view(term) != "dumb";
#endif
}

// на Windows задаёт кодировку UTF-8 для ввода и вывода
void configureEncoding() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

} 

// читает параметры, которые указаны после имени программы при запуске
std::optional<Options> parseOptions(int argc, char* argv[], std::ostream& errors) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--help" || flag == "-h") {
            options.help = true;
        } else if (flag == "--plain") {
            options.plain = true;
        } else if (flag == "--no-save") {
            options.save = false;
        } else if (flag == "--color=auto") {
            options.color = ColorMode::Auto;
        } else if (flag == "--color=always") {
            options.color = ColorMode::Always;
        } else if (flag == "--color=never") {
            options.color = ColorMode::Never;
        } else if (flag == "--history") {
            if (++i >= argc || argv[i][0] == '\0') {
                errors << "После --history укажите путь к файлу.\n";
                return std::nullopt;
            }
            options.archive = std::filesystem::u8path(argv[i]);
        } else {
            errors << "Неизвестный параметр: " << flag << '\n';
            return std::nullopt;
        }
    }
    return options;
}

// решает, как игра будет выглядеть в текущем терминале
Capabilities terminalCapabilities(const Options& options) {
    configureEncoding();
    const bool interactive = haveTerminal();
    const bool ansi = interactive && !options.plain && enableColors();
    const bool noColor = std::getenv("NO_COLOR") != nullptr;
    const bool color = !options.plain && (options.color == ColorMode::Always ||
                       (ansi && !noColor && options.color == ColorMode::Auto));
    return {color, !options.plain && (interactive || color), ansi && color, columns()};
}

// печатает справку по параметрам запуска.
void printUsage(std::ostream& out) {
    out << "Крестики-нолики\n"
           "Запуск: tictactoe [параметры]\n\n"
           "  -h, --help                     Справка\n"
           "  --plain                        Простое поле без цвета и очистки экрана\n"
           "  --color=auto|always|never      Управление цветом\n"
           "  --history <файл>               Другой файл истории\n"
           "  --no-save                      Счёт только до выхода\n";
}

} 