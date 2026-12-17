#include "game.hpp"
#include <algorithm>

namespace ttt {
namespace {

constexpr std::array<int, 9> preference{5, 1, 3, 7, 9, 2, 4, 6, 8};

// ищет клетку, в которой можно выиграть за один ход
std::optional<int> winningMove(const Board& board, Mark mark) {
    for (const auto cell : preference) {
        Board next = board;
        if (next.place(cell, mark) && winningMark(next.evaluate().result) == mark) {
            return cell;
        }
    }
    return std::nullopt;
}

}

// два конструктора для обычной игры и для тестов
RandomStrategy::RandomStrategy() : RandomStrategy(std::random_device{}()) {}

RandomStrategy::RandomStrategy(std::uint32_t seed) : engine_(seed) {}

// выбирает случайную свободную клетку на лёгком уровне
std::optional<int> RandomStrategy::choose(const Board& board, Mark ownMark) {
    if (ownMark == Mark::Empty || board.evaluate().result != Result::Playing) {
        return std::nullopt;
    }
    const auto moves = board.available();
    std::uniform_int_distribution<std::size_t> index(0, moves.size() - 1);
    return moves[index(engine_)];
}

// ход компьютера на среднем уровне
std::optional<int> TacticalStrategy::choose(const Board& board, Mark ownMark) {
    if (ownMark == Mark::Empty || board.evaluate().result != Result::Playing) {
        return std::nullopt;
    }
    if (const auto win = winningMove(board, ownMark)) {
        return win;
    }
    if (const auto block = winningMove(board, opponent(ownMark))) {
        return block;
    }
    return random_.choose(board, ownMark);
}

// получает поле и оценивает, чем может закончиться партия из этой позиции при лучших ходах обеих сторон
int MinimaxStrategy::evaluate(const Board& board, Mark turn, Mark ownMark, int depth) {
    const auto result = board.evaluate().result;
    if (result == Result::Draw) {
        return 0;
    }
    if (result != Result::Playing) {
        return winningMark(result) == ownMark ? 10 - depth : depth - 10;
    }

    const int key = board.positionKey() * 3 + static_cast<int>(turn);
    if (const auto known = scores_.find(key); known != scores_.end()) {
        return known->second;
    }

    const bool maximizing = turn == ownMark;
    int best = maximizing ? -11 : 11;
    for (const auto cell : board.available()) {
        Board next = board;
        next.place(cell, turn);
        const int value = evaluate(next, opponent(turn), ownMark, depth + 1);
        best = maximizing ? std::max(best, value) : std::min(best, value);
    }
    scores_.emplace(key, best);
    return best;
}

// использует оценки из evaluate(), чтобы вернуть конкретный номер клетки
std::optional<int> MinimaxStrategy::choose(const Board& board, Mark ownMark) {
    if (ownMark == Mark::Empty || board.evaluate().result != Result::Playing) {
        return std::nullopt;
    }
    scores_.clear();
    int best = -11;
    std::optional<int> move;
    for (const auto cell : preference) {
        Board next = board;
        if (!next.place(cell, ownMark)) {
            continue;
        }
        const int value = evaluate(next, opponent(ownMark), ownMark, 1);
        if (value > best) {
            best = value;
            move = cell;
        }
    }
    return move;
}

// получает выбранный уровень и создаёт нужный объект
std::unique_ptr<MoveStrategy> makeStrategy(Level level) {
    switch (level) {
        case Level::Easy: return std::make_unique<RandomStrategy>();
        case Level::Tactical: return std::make_unique<TacticalStrategy>();
        case Level::Expert: return std::make_unique<MinimaxStrategy>();
    }
    return std::make_unique<TacticalStrategy>();
}

} 