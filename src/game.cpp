#include "game.hpp"
#include <algorithm>
#include <utility>

namespace ttt {
namespace {

constexpr std::array<Line, 8> lines{{
    {1, 2, 3}, {4, 5, 6}, {7, 8, 9},
    {1, 4, 7}, {2, 5, 8}, {3, 6, 9},
    {1, 5, 9}, {3, 5, 7}
}};

// номер клетки от 1 до 9
bool validCell(int cell) {
    return cell >= 1 && cell <= 9;
}

}

// возвращает символ соперника
Mark opponent(Mark mark) {
    switch (mark) {
        case Mark::X: return Mark::O;
        case Mark::O: return Mark::X;
        case Mark::Empty: return Mark::Empty;
    }
    return Mark::Empty;
}

// превращает Mark в символ для вывода
char symbol(Mark mark) {
    switch (mark) {
        case Mark::X: return 'X';
        case Mark::O: return 'O';
        case Mark::Empty: return ' ';
    }
    return ' ';
}

// название режима 
std::string_view modeName(Mode mode) {
    switch (mode) {
        case Mode::Solo: return "С компьютером";
        case Mode::Local: return "Вдвоём";
    }
    return {};
}

// название сложности 
std::string_view levelName(Level level) {
    switch (level) {
        case Level::Easy: return "Лёгкий";
        case Level::Tactical: return "Тактика";
        case Level::Expert: return "Minimax";
    }
    return {};
}

// название результата
std::string_view resultName(Result result) {
    switch (result) {
        case Result::Playing: return "Партия идёт";
        case Result::XWins: return "Победа X";
        case Result::OWins: return "Победа O";
        case Result::Draw: return "Ничья";
    }
    return {};
}

// возвращает символ победителя или Empty
Mark winningMark(Result result) {
    if (result == Result::XWins) {
        return Mark::X;
    }
    if (result == Result::OWins) {
        return Mark::O;
    }
    return Mark::Empty;
}

// сравнивает настройки двух партий
bool Settings::operator==(const Settings& other) const {
    return mode == other.mode && (mode == Mode::Local ||
           (level == other.level && human == other.human));
}

// возвращает содержимое клетки
Mark Board::at(int cell) const {
    if (!validCell(cell)) {
        return Mark::Empty;
    }
    return cells_[static_cast<std::size_t>(cell - 1)];
}

// ставит X или O в свободную клетку
bool Board::place(int cell, Mark mark) {
    if (!free(cell) || mark == Mark::Empty) {
        return false;
    }
    cells_[static_cast<std::size_t>(cell - 1)] = mark;
    return true;
}

// проверяет, что номер клетки допустимый и клетка свободна
bool Board::free(int cell) const {
    return validCell(cell) && at(cell) == Mark::Empty;
}

// проверяет, заполнено ли поле
bool Board::full() const {
    return std::find(cells_.begin(), cells_.end(), Mark::Empty) == cells_.end();
}

// собирает номера всех свободных клеток
std::vector<int> Board::available() const {
    std::vector<int> moves;
    moves.reserve(cells_.size());
    for (int cell = 1; cell <= 9; ++cell) {
        if (free(cell)) {
            moves.push_back(cell);
        }
    }
    return moves;
}

// проверяет восемь выигрышных линий
Evaluation Board::evaluate() const {
    for (const auto& line : lines) {
        const auto first = at(line.front());
        if (first != Mark::Empty && first == at(line[1]) && first == at(line[2])) {
            return {first == Mark::X ? Result::XWins : Result::OWins, line};
        }
    }
    return {full() ? Result::Draw : Result::Playing, std::nullopt};
}

// кодирует поле одним числом
int Board::positionKey() const {
    int key = 0;
    for (const auto mark : cells_) {
        key = key * 3 + static_cast<int>(mark);
    }
    return key;
}

// проверяет ход, записывает его в список, ставит символ и вычисляет результат
PlayError Round::play(int cell) {
    if (state_.result != Result::Playing) {
        return PlayError::Finished;
    }
    if (!validCell(cell)) {
        return PlayError::OutOfRange;
    }
    if (!board_.free(cell)) {
        return PlayError::Occupied;
    }
    moves_.push_back({cell, turn_});
    board_.place(cell, turn_);
    state_ = board_.evaluate();
    if (state_.result == Result::Playing) {
        turn_ = opponent(turn_);
    }
    return PlayError::None;
}

// удаляет последний ход, восстанавливает поле по оставшимся ходам и пересчитывает очередь
bool Round::undo() {
    if (moves_.empty()) {
        return false;
    }
    moves_.pop_back();
    board_ = {};
    for (const auto& move : moves_) {
        board_.place(move.cell, move.mark);
    }
    state_ = board_.evaluate();
    turn_ = moves_.empty() ? Mark::X : opponent(moves_.back().mark);
    return true;
}

// создаёт объект игры и запускает первую партию с переданными настройками
Game::Game(Settings settings) {
    start(settings);
}

// сбрасывает партию и выбирает стратегию для игры против компьютера
void Game::start(Settings settings) {
    auto nextStrategy = settings.mode == Mode::Solo ? makeStrategy(settings.level) : nullptr;
    settings_ = settings;
    round_ = {};
    strategy_ = std::move(nextStrategy);
}

// определяет, сейчас ли очередь компьютера
bool Game::computerTurn() const {
    return strategy_ && round_.state().result == Result::Playing &&
           round_.turn() != settings_.human;
}

// проверяет, можно ли отменить ход
bool Game::canUndo() const {
    if (round_.state().result != Result::Playing) {
        return false;
    }
    const auto& moves = round_.moves();
    if (settings_.mode == Mode::Local) {
        return !moves.empty();
    }
    return std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
        return move.mark == settings_.human;
    });
}

// передаёт ход человека в Round::play(), если сейчас его очередь
PlayError Game::playHuman(int cell) {
    if (computerTurn()) {
        return PlayError::ComputerTurn;
    }
    return round_.play(cell);
}

// просит выбранную стратегию найти клетку и делает ход через Round::play()
std::optional<int> Game::playComputer() {
    if (!computerTurn()) {
        return std::nullopt;
    }
    auto cell = strategy_->choose(round_.board(), round_.turn());
    if (cell && round_.play(*cell) == PlayError::None) {
        return cell;
    }
    return std::nullopt;
}

// в игре с компьютером отменяет ход человека и ответ компьютера, если он уже был сделан
bool Game::undoTurn() {
    if (!canUndo()) {
        return false;
    }
    if (settings_.mode == Mode::Local) {
        return round_.undo();
    }
    if (round_.moves().back().mark != settings_.human) {
        round_.undo();
    }
    return round_.undo();
}

// увеличивает счётчик побед или ничьих 
void Score::add(Result result) {
    switch (result) {
        case Result::XWins: ++x; break;
        case Result::OWins: ++o; break;
        case Result::Draw: ++draws; break;
        case Result::Playing: break;
    }
}

// создаёт запись завершённой партии с настройками, результатом, временем и списком ходов
std::optional<Record> makeRecord(const Game& game, std::time_t finished) {
    const auto& round = game.round();
    if (round.state().result == Result::Playing) {
        return std::nullopt;
    }
    return Record{game.settings(), round.state().result, finished, round.moves()};
}

// заново проигрывает указанное число ходов из записи и проверяет, что они допустимы
std::optional<Round> restoreRound(const Record& record, std::size_t moveCount) {
    if (moveCount > record.moves.size()) {
        return std::nullopt;
    }
    Round round;
    for (std::size_t i = 0; i < moveCount; ++i) {
        const auto move = record.moves[i];
        if (move.mark != round.turn() || round.play(move.cell) != PlayError::None) {
            return std::nullopt;
        }
    }
    if (moveCount == record.moves.size() && round.state().result != record.result) {
        return std::nullopt;
    }
    return round;
}

// кладёт новую запись в начало истории
void addRecord(Archive& archive, Record record) {
    archive.recent.insert(archive.recent.begin(), std::move(record));
    archive.score.add(archive.recent.front().result);
    if (archive.recent.size() > Archive::limit) {
        archive.recent.resize(Archive::limit);
    }
}

} 