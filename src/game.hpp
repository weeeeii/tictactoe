#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ttt {

enum class Mark { Empty, X, O };    // состояние клетки
enum class Mode { Solo, Local };    // режим игры
enum class Level { Easy, Tactical, Expert };    // сложность компьютера
enum class Result { Playing, XWins, OWins, Draw };  // исход партии
enum class PlayError { None, Finished, OutOfRange, Occupied, ComputerTurn };    // результат попытки сделать ход

using Line = std::array<int, 3>;

Mark opponent(Mark mark);   // символ соперника
char symbol(Mark mark);     // символ для вывода в терминал
std::string_view modeName(Mode mode);   // название режима
std::string_view levelName(Level level);    // название сложности
std::string_view resultName(Result result); // текст результата
Mark winningMark(Result result);    // символ победителя

// один ход
struct Move {
    int cell;
    Mark mark;
};

// результат проверки поля и номера выигрышных клеток при победе
struct Evaluation {
    Result result = Result::Playing;
    std::optional<Line> line;
};

// режим, сложность и символ человека
struct Settings {
    Mode mode = Mode::Solo;
    Level level = Level::Tactical;
    Mark human = Mark::X;

    bool operator==(const Settings& other) const;
    bool operator!=(const Settings& other) const { return !(*this == other); }
};

// игровое поле
class Board {
    std::array<Mark, 9> cells_{};

public:
    Mark at(int cell) const;    // содержимое клетки
    bool place(int cell, Mark mark);    // ставит символ в свободную клетку
    bool free(int cell) const;  // проверяет, что номер допустим и клетка свободна
    bool full() const;  // проверяет, заполнены ли все 9 клеток
    std::vector<int> available() const; // возвращает список свободных клеток
    Evaluation evaluate() const;    // определяет состояние партии и находит выигрышную линию при победе
    int positionKey() const;    // кодирует расположение символов и пустых клеток одним числом
};

// общий интерфейс для трёх уровней сложности
class MoveStrategy {
public:
    virtual ~MoveStrategy() = default;
    virtual std::optional<int> choose(const Board& board, Mark ownMark) = 0;
};

// стратегия выбора случайной свободной клетки
class RandomStrategy final : public MoveStrategy {
    std::mt19937 engine_;

public:
    RandomStrategy();
    explicit RandomStrategy(std::uint32_t seed);
    std::optional<int> choose(const Board& board, Mark ownMark) override;
};

// ищет победный ход, затем блокирует соперника или ходит случайно
class TacticalStrategy final : public MoveStrategy {
    RandomStrategy random_;

public:
    std::optional<int> choose(const Board& board, Mark ownMark) override;
};

// оценивает ходы при лучшей игре обеих сторон
class MinimaxStrategy final : public MoveStrategy {
    std::unordered_map<int, int> scores_;

    int evaluate(const Board& board, Mark turn, Mark ownMark, int depth);

public:
    std::optional<int> choose(const Board& board, Mark ownMark) override;
};

std::unique_ptr<MoveStrategy> makeStrategy(Level level);

// состояние одной партии
class Round {
    Board board_;   // текущее поле
    std::vector<Move> moves_;   // список сделанных ходов
    Mark turn_ = Mark::X;   // чей сейчас ход
    Evaluation state_;  // результат последней проверки поля

public:
    PlayError play(int cell);   // делает ход текущим символом и обновляет состояние партии
    bool undo();    // удаляет последний ход
    const Board& board() const { return board_; }
    const std::vector<Move>& moves() const { return moves_; }
    Mark turn() const { return turn_; }
    const Evaluation& state() const { return state_; }
};

// текущая партия и управление тем, кто делает ход
class Game {
    Settings settings_; // режим, сложность и символ человека
    Round round_;   // текущая партия со своим полем, ходами и результатом
    std::unique_ptr<MoveStrategy> strategy_;    // стратегия компьютера

public:
    explicit Game(Settings settings = {});  // создание игры с переданными настройками
    void start(Settings settings);  // начинает новую партию
    const Settings& settings() const { return settings_; }  // текущие настройки игры
    const Round& round() const { return round_; }   // текущая партия
    bool computerTurn() const;  // проверяет, идёт ли партия и сейчас ли ход компьютера
    bool canUndo() const;   // доступна ли отмена?
    PlayError playHuman(int cell);  // принимает номер клетки от человека
    std::optional<int> playComputer();  // выбирает клетку по стратегии и делает ход, если очередь компьютера
    bool undoTurn();    // выполняет отмену
};

// одна завершённая партия
struct Record {
    Settings settings;
    Result result;
    std::time_t finished;
    std::vector<Move> moves;
};

// счёт побед X, побед O и ничьих
struct Score {
    std::uint64_t x = 0;
    std::uint64_t o = 0;
    std::uint64_t draws = 0;

    std::uint64_t total() const { return x + o + draws; }
    void add(Result result);
};

// общий счёт и список последних партий
struct Archive {
    static constexpr std::size_t limit = 30;
    Score score;
    std::vector<Record> recent;
};

std::optional<Record> makeRecord(const Game& game, std::time_t finished);
std::optional<Round> restoreRound(const Record& record, std::size_t moveCount);
void addRecord(Archive& archive, Record record);

enum class LoadError { None, Unreadable, Invalid };

struct LoadedArchive {
    Archive archive;
    LoadError error = LoadError::None;
};

class HistoryStore {
    std::filesystem::path path_;

public:
    explicit HistoryStore(std::filesystem::path path);
    LoadedArchive load() const;
    bool save(const Archive& archive) const;
};

} 