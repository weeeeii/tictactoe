#include "terminal.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <ctime>
#include <istream>
#include <utility>

namespace ttt::console {
namespace {

constexpr std::size_t perPage = 6;

// убирает пробелы по краям и переводит одиночную букву в нижний регистр
std::string normalize(std::string value) {
    constexpr auto whitespace = " \t\r\n";
    const auto start = value.find_first_not_of(whitespace);
    if (start == std::string::npos) {
        return {};
    }
    const auto end = value.find_last_not_of(whitespace);
    value = value.substr(start, end - start + 1);
    if (value.size() == 1) {
        value.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(value.front())));
    }
    return value;
}

// преобразует строку в целое число
std::optional<int> integer(std::string_view value) {
    if (value.empty()) {
        return std::nullopt;
    }
    int number = 0;
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end) {
        return std::nullopt;
    }
    return number;
}

// подбирает текст для ошибки хода
std::string playError(PlayError error) {
    switch (error) {
        case PlayError::None: return {};
        case PlayError::Finished: return "Партия завершена. Нажмите r, чтобы сыграть ещё.";
        case PlayError::OutOfRange: return "Номер клетки должен быть от 1 до 9.";
        case PlayError::Occupied: return "Клетка занята. Попробуйте другую.";
        case PlayError::ComputerTurn: return "Сейчас ход компьютера.";
    }
    return {};
}

} 

// создаёт игровой сеанс и загружает историю, если сохранение включено
Session::Session(std::istream& in, std::ostream& out, Capabilities features, const Options& options)
    : in_(in), renderer_(out, features) {
    if (!options.save) {
        return;
    }
    store_.emplace(options.archive);
    auto history = store_->load();
    archive_ = std::move(history.archive);
    if (history.error != LoadError::None) {
        readOnlyArchive_ = true;
        archiveNotice_ = "История недоступна. Счёт будет храниться до выхода.";
    }
}

// выбирает надпись перед курсором
std::string_view Session::promptLabel() const {
    switch (screen_) {
        case Screen::Home: return "Режим";
        case Screen::Level: return "Сложность";
        case Screen::Mark: return "Символ";
        case Screen::Play:
            return game_.round().state().result == Result::Playing ? "Ваш выбор" : "Дальше";
        case Screen::History: return "Партия";
        case Screen::Replay: return "Повтор";
        case Screen::Exit: return {};
    }
    return {};
}

// запускает главный цикл: показывает экран, ждёт ввода и обрабатывает команду
void Session::run() {
    while (screen_ != Screen::Exit) {
        draw();
        renderer_.prompt(promptLabel());
        std::string line;
        if (!std::getline(in_, line)) {
            break;
        }
        note({});
        command(normalize(std::move(line)));
    }
    renderer_.farewell();
}

// показывает текущий экран: меню, поле, историю или повтор
void Session::draw() {
    switch (screen_) {
        case Screen::Home:
            renderer_.home(archive_.score, message_.empty() ? archiveNotice_ : message_);
            break;
        case Screen::Level:
            renderer_.chooseLevel(message_);
            break;
        case Screen::Mark:
            renderer_.chooseMark(chosenLevel_, message_);
            break;
        case Screen::Play:
            renderer_.play(game_, archive_.score, message_, warning_);
            break;
        case Screen::History:
            renderer_.history(archive_, page_, perPage, message_.empty() ? archiveNotice_ : message_);
            break;
        case Screen::Replay: {
            const auto& record = archive_.recent[*replay_];
            if (const auto round = restoreRound(record, replayStep_)) {
                renderer_.replay(record, *round, replayStep_, message_);
            } else {
                screen_ = Screen::History;
                fail("Не удалось восстановить эту партию.");
                renderer_.history(archive_, page_, perPage, message_);
            }
            break;
        }
        case Screen::Exit:
            break;
    }
}

// обрабатывает выход и возврат в меню, а остальные команды передаёт обработчику текущего экрана
void Session::command(const std::string& value) {
    if (value == "q") {
        screen_ = Screen::Exit;
        return;
    }
    if (value == "m") {
        goHome();
        return;
    }
    switch (screen_) {
        case Screen::Home: homeCommand(value); break;
        case Screen::Level: levelCommand(value); break;
        case Screen::Mark: markCommand(value); break;
        case Screen::Play: playCommand(value); break;
        case Screen::History: historyCommand(value); break;
        case Screen::Replay: replayCommand(value); break;
        case Screen::Exit: break;
    }
}

// отвечает за выбор пункта главного меню
void Session::homeCommand(const std::string& value) {
    if (value == "1") {
        start({Mode::Local, Level::Tactical, Mark::X});
    } else if (value == "2") {
        screen_ = Screen::Level;
    } else if (value == "3") {
        page_ = 0;
        screen_ = Screen::History;
    } else if (value == "0") {
        screen_ = Screen::Exit;
    } else {
        fail("Выберите пункт меню от 0 до 3.");
    }
}

// сохраняет выбранную сложность и открывает выбор символа
void Session::levelCommand(const std::string& value) {
    const auto number = integer(value);
    if (number && *number >= 1 && *number <= 3) {
        chosenLevel_ = static_cast<Level>(*number - 1);
        screen_ = Screen::Mark;
    } else if (value == "0") {
        goHome();
    } else {
        fail("Введите номер уровня от 1 до 3.");
    }
}

// принимает выбор X или O и запускает партию с компьютером
void Session::markCommand(const std::string& value) {
    if (value == "1" || value == "2") {
        start({Mode::Solo, chosenLevel_, value == "1" ? Mark::X : Mark::O});
    } else if (value == "0") {
        screen_ = Screen::Level;
    } else {
        fail("Введите 1 для X или 2 для O.");
    }
}

// начинает партию и делает ход за компьютер, если его очередь
void Session::start(Settings settings) {
    game_.start(settings);
    screen_ = Screen::Play;
    note({});
    computerMove();
}

// возвращает в главное меню
void Session::goHome() {
    screen_ = Screen::Home;
    replay_.reset();
}

// делает ход компьютера, если сейчас его очередь
void Session::computerMove() {
    if (!game_.computerTurn()) {
        return;
    }
    if (const auto move = game_.playComputer()) {
        note("Компьютер выбрал клетку " + std::to_string(*move) + ".");
        finish();
    } else {
        fail("Компьютер не смог выбрать ход. Начните партию заново.");
    }
}

// если партия закончилась, обновляет счёт и сохраняет результат в истории
void Session::finish() {
    auto record = makeRecord(game_, std::time(nullptr));
    if (!record) {
        return;
    }
    addRecord(archive_, std::move(*record));
    if (readOnlyArchive_) {
        fail(archiveNotice_);
        return;
    }
    if (store_ && !store_->save(archive_)) {
        archiveNotice_ = "Не удалось записать историю. Счёт доступен до выхода.";
        fail(archiveNotice_);
        return;
    }
    archiveNotice_.clear();
}

// пытается отменить ход и сообщает, получилось ли
void Session::undo() {
    if (game_.undoTurn()) {
        note("Ход отменён.");
    } else {
        fail("В этой позиции отменить ход нельзя.");
    }
}

// обрабатывает номер клетки, отмену хода и перезапуск партии
void Session::playCommand(const std::string& value) {
    if (value == "r") {
        start(game_.settings());
        return;
    }
    if (value == "u") {
        undo();
        return;
    }
    const auto cell = integer(value);
    if (!cell) {
        fail("Введите номер клетки или одну из команд на экране.");
        return;
    }
    const auto error = game_.playHuman(*cell);
    if (error != PlayError::None) {
        fail(playError(error));
        return;
    }
    finish();
    computerMove();
}

// листает список завершённых партий и открывает выбранную партию для повтора
void Session::historyCommand(const std::string& value) {
    const auto start = page_ * perPage;
    const auto end = std::min(start + perPage, archive_.recent.size());
    if (value == "n" && end < archive_.recent.size()) {
        ++page_;
        return;
    }
    if (value == "p" && page_ > 0) {
        --page_;
        return;
    }
    const auto number = integer(value);
    if (number && *number > 0) {
        const auto entry = static_cast<std::size_t>(*number - 1);
        if (entry >= start && entry < end) {
            replay_ = entry;
            replayStep_ = archive_.recent[entry].moves.size();
            screen_ = Screen::Replay;
            return;
        }
    }
    fail(archive_.recent.empty() ? "Сыграйте партию, чтобы появилась история."
                                : "Выберите номер видимой партии или команду страницы.");
}

// переключает ходы в повторе или возвращает к списку партий
void Session::replayCommand(const std::string& value) {
    const auto last = archive_.recent[*replay_].moves.size();
    if (value == "h") {
        replay_.reset();
        screen_ = Screen::History;
    } else if (value == "f") {
        replayStep_ = 0;
    } else if (value == "l") {
        replayStep_ = last;
    } else if (value == "p" && replayStep_ > 0) {
        --replayStep_;
    } else if (value == "n" && replayStep_ < last) {
        ++replayStep_;
    } else {
        fail("Выберите команду повтора, указанную под полем.");
    }
}

// сохраняет сообщение, которое будет показано как предупреждение
void Session::fail(std::string message) {
    message_ = std::move(message);
    warning_ = true;
}

// сохраняет обычное сообщение или очищает его, если передана пустая строка
void Session::note(std::string message) {
    message_ = std::move(message);
    warning_ = false;
}

} 