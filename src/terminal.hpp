#pragma once
#include "game.hpp"
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

namespace ttt::console {

enum class ColorMode { Auto, Always, Never }; // режим цвета

// как запустить игру?
struct Options {
    ColorMode color = ColorMode::Auto;  // использовать ли цвет?
    bool plain = false; // простой режим выключен
    bool save = true;   // история сохраняется на диск
    bool help = false;  // показывать ли справку?
    std::filesystem::path archive = ".tictactoe-history.txt";   // история хранится в этом файле
};

// как будет выглядеть вывод?
struct Capabilities {
    bool color = false; // раскрашивать ли текст?
    bool unicode = false;   // использовать ли символы Unicode для поля?
    bool clear = false; // очищать ли экран перед отрисовкой меню или поля?
    unsigned width = 80;    // сколько колонок помещается по ширине окна терминала?
};

std::optional<Options> parseOptions(int argc, char* argv[], std::ostream& errors);  // читает параметры команды
Capabilities terminalCapabilities(const Options& options);  // берёт настройки запуска и проверяет терминал
void printUsage(std::ostream& out); // печатает справку по запуску в переданный поток

enum class Tone { Muted, Accent, X, O, Warning, Banner, XCell, OCell }; // стили оформления в терминале

// собирает и выводит экраны игры в терминал
class Renderer {
    std::ostream& out_; // ссылка на поток вывода
    Capabilities features_; // настройки отображения

    std::string paint(std::string_view text, Tone tone) const;  // добавляет цвет к тексту, если он включён
    void heading(std::string_view context, std::string_view title,  // шапка, заголовок и пояснение, если оно передано
                 std::string_view detail = {});
    void row(std::string_view key, std::string_view name, std::string_view detail = {});    // пункт меню
    void rule();    // горизонтальная линия
    void notice(std::string_view message);  // предупреждение
    void board(const Round& round); // рисует поле и выделяет выигрышные клетки
    void scoreline(const Score& score); // победы X, победы O, ничьи и общее число партий
    void spacer();  // пустая строка

public:
    Renderer(std::ostream& out, Capabilities features); // запоминает поток вывода и настройки терминала
    void home(const Score& score, std::string_view warning);    // главное меню
    void chooseLevel(std::string_view warning); // выбор сложности
    void chooseMark(Level level, std::string_view warning); // выбор X или O
    void play(const Game& game, const Score& score, std::string_view message, bool warning);    // текущая партия
    void history(const Archive& archive, std::size_t page, std::size_t pageSize,    // нужная страница списка завершённых партий
                 std::string_view warning);
    void replay(const Record& record, const Round& round, std::size_t count,    // поле на выбранном ходу сохранённой партии
                std::string_view warning);
    void prompt(std::string_view name); // приглашение к вводу
    void farewell();    // прощание
};

enum class Screen { Home, Level, Mark, Play, History, Replay, Exit };   // на каком экране сейчас игрок?

// связывает ввод игрока, правила игры, вывод на экран и историю
class Session {
    std::istream& in_; // поток ввода команд игрока
    Renderer renderer_; // отрисовщик экранов
    Game game_; // текущая игра
    std::optional<HistoryStore> store_; // доступ к файлу истории, если включено сохранение
    Archive archive_; // счёт и история партий в памяти
    Screen screen_ = Screen::Home; // какой экран сейчас открыт?
    Level chosenLevel_ = Level::Tactical; // выбранная сложность для новой партии
    std::size_t page_ = 0; // номер страницы истории, отсчёт с нуля
    std::optional<std::size_t> replay_; // индекс выбранной для повтора партии
    std::size_t replayStep_ = 0; // сколько ходов показано в повторе?
    std::string message_; // сообщение после последней команды
    std::string archiveNotice_; // сообщение о проблеме с файлом истории
    bool warning_ = false; // выделять ли сообщение как предупреждение?
    bool readOnlyArchive_ = false; // сохранение в файл отключено после ошибки загрузки

    std::string_view promptLabel() const; // надпись перед вводом на текущем экране
    void draw(); // показывает текущий экран
    void command(const std::string& value); // обрабатывает выход, возврат в меню и команды текущего экрана
    void homeCommand(const std::string& value); // выбор пункта главного меню
    void levelCommand(const std::string& value); // выбор сложности
    void markCommand(const std::string& value); // выбор X или O и запуск партии
    void playCommand(const std::string& value); // ход, отмена или перезапуск партии
    void historyCommand(const std::string& value); // листание истории и выбор партии для повтора
    void replayCommand(const std::string& value); // переключение между ходами в повторе
    void goHome(); // возвращает в главное меню
    void start(Settings settings); // запускает партию с выбранными настройками
    void computerMove(); // делает ход компьютера, если его очередь
    void finish(); // добавляет завершённую партию в историю
    void undo(); // пытается отменить ход и сообщает результат
    void fail(std::string message); // сохраняет предупреждение
    void note(std::string message); // сохраняет обычное сообщение

public:
    Session(std::istream& in, std::ostream& out, Capabilities features,
            const Options& options); // настраивает сеанс и загружает историю, если сохранение включено
    void run(); // показывает экран, читает ввод и обрабатывает команды
};

}