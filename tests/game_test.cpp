#include "game.hpp"
#include <gtest/gtest.h>
#include <array>
#include <fstream>

using namespace ttt;

namespace {

TEST(BoardTest, DetectsAllWinningLinesForBothMarks) {
    constexpr std::array<Line, 8> lines{{
        {1, 2, 3}, {4, 5, 6}, {7, 8, 9},
        {1, 4, 7}, {2, 5, 8}, {3, 6, 9}, {1, 5, 9}, {3, 5, 7}
    }};
    for (const auto& line : lines) {
        for (const auto mark : {Mark::X, Mark::O}) {
            SCOPED_TRACE(::testing::Message() << symbol(mark) << " "
                << line[0] << " " << line[1] << " " << line[2]);
            Board board;
            for (const int cell : line) {
                ASSERT_TRUE(board.place(cell, mark));
            }
            const auto evaluation = board.evaluate();
            EXPECT_EQ(mark, winningMark(evaluation.result));
            EXPECT_EQ(line, evaluation.line);
        }
    }
}

TEST(RoundTest, RejectsInvalidMovesAndCanUndoAValidMove) {
    Round round;
    EXPECT_EQ(PlayError::OutOfRange, round.play(0));
    EXPECT_EQ(PlayError::OutOfRange, round.play(10));
    ASSERT_EQ(PlayError::None, round.play(5));
    EXPECT_EQ(PlayError::Occupied, round.play(5));
    EXPECT_EQ(Mark::O, round.turn());

    ASSERT_TRUE(round.undo());
    EXPECT_EQ(Mark::X, round.turn());
    EXPECT_TRUE(round.board().free(5));
    EXPECT_FALSE(round.undo());
}

TEST(RoundTest, DetectsLastMoveWinAndRejectsMovesAfterIt) {
    Round round;
    for (const int cell : {1, 2, 3, 4, 5, 7, 6, 8, 9}) {
        ASSERT_EQ(PlayError::None, round.play(cell)) << "Клетка " << cell;
    }
    EXPECT_TRUE(round.board().full());
    EXPECT_EQ(Result::XWins, round.state().result);
    EXPECT_EQ(PlayError::Finished, round.play(4));
}

TEST(StrategyTest, RandomChoosesOnlyFreeCells) {
    Board board;
    ASSERT_TRUE(board.place(1, Mark::X));
    ASSERT_TRUE(board.place(2, Mark::X));
    ASSERT_TRUE(board.place(4, Mark::O));
    ASSERT_TRUE(board.place(5, Mark::O));

    RandomStrategy random(18);
    for (int sample = 0; sample < 100; ++sample) {
        const auto choice = random.choose(board, Mark::O);
        ASSERT_TRUE(choice.has_value());
        EXPECT_TRUE(board.free(*choice)) << "Клетка " << *choice;
    }
}

TEST(StrategyTest, TacticalPrefersWinningMoveToBlocking) {
    Board board;
    ASSERT_TRUE(board.place(1, Mark::X));
    ASSERT_TRUE(board.place(2, Mark::X));
    ASSERT_TRUE(board.place(4, Mark::O));
    ASSERT_TRUE(board.place(5, Mark::O));

    TacticalStrategy tactics;
    EXPECT_EQ(6, tactics.choose(board, Mark::O));
}

TEST(StrategyTest, TacticalBlocksOpponentAndRejectsEmptyMark) {
    Board board;
    ASSERT_TRUE(board.place(1, Mark::X));
    ASSERT_TRUE(board.place(2, Mark::X));
    ASSERT_TRUE(board.place(5, Mark::O));

    TacticalStrategy tactics;
    EXPECT_EQ(3, tactics.choose(board, Mark::O));
    EXPECT_EQ(std::nullopt, tactics.choose(board, Mark::Empty));
}

TEST(StrategyTest, RandomAndTacticalDoNotPlayAfterWin) {
    Board board;
    for (const int cell : {4, 5, 6}) {
        ASSERT_TRUE(board.place(cell, Mark::O));
    }

    TacticalStrategy tactics;
    RandomStrategy random(18);
    EXPECT_EQ(std::nullopt, tactics.choose(board, Mark::X));
    EXPECT_EQ(std::nullopt, random.choose(board, Mark::X));
}

void verifyMinimax(const Round& round, Mark bot, MinimaxStrategy& strategy) {
    if (round.state().result != Result::Playing) {
        EXPECT_NE(opponent(bot), winningMark(round.state().result));
        return;
    }
    if (round.turn() == bot) {
        auto next = round;
        const auto choice = strategy.choose(next.board(), bot);
        ASSERT_TRUE(choice.has_value());
        SCOPED_TRACE(::testing::Message() << symbol(bot) << " → " << *choice);
        ASSERT_EQ(PlayError::None, next.play(*choice));
        verifyMinimax(next, bot, strategy);
        return;
    }
    for (const int cell : round.board().available()) {
        auto next = round;
        SCOPED_TRACE(::testing::Message() << symbol(round.turn()) << " → " << cell);
        ASSERT_EQ(PlayError::None, next.play(cell));
        verifyMinimax(next, bot, strategy);
    }
}

TEST(MinimaxTest, NeverLosesPlayingX) {
    MinimaxStrategy strategy;
    verifyMinimax({}, Mark::X, strategy);
}

TEST(MinimaxTest, NeverLosesPlayingO) {
    MinimaxStrategy strategy;
    verifyMinimax({}, Mark::O, strategy);
}

TEST(GameTest, UndoesHumanAndComputerMovesButKeepsOpeningMove) {
    Game game({Mode::Solo, Level::Expert, Mark::O});
    EXPECT_TRUE(game.computerTurn());
    EXPECT_FALSE(game.canUndo());
    EXPECT_EQ(PlayError::ComputerTurn, game.playHuman(5));
    ASSERT_EQ(5, game.playComputer());
    EXPECT_FALSE(game.canUndo());

    ASSERT_EQ(PlayError::None, game.playHuman(1));
    EXPECT_TRUE(game.canUndo());
    ASSERT_TRUE(game.undoTurn());
    EXPECT_FALSE(game.computerTurn());
    EXPECT_TRUE(game.round().board().free(1));

    ASSERT_EQ(PlayError::None, game.playHuman(1));
    ASSERT_TRUE(game.playComputer().has_value());
    ASSERT_TRUE(game.undoTurn());
    EXPECT_EQ(1u, game.round().moves().size());
    EXPECT_EQ(Mark::X, game.round().board().at(5));
}

TEST(GameTest, CanRestartInLocalModeAndUndoOneMove) {
    Game game({Mode::Solo, Level::Expert, Mark::O});
    game.start({Mode::Local, Level::Expert, Mark::O});
    ASSERT_EQ(PlayError::None, game.playHuman(1));
    EXPECT_FALSE(game.computerTurn());
    ASSERT_TRUE(game.undoTurn());
    EXPECT_TRUE(game.round().moves().empty());
}

TEST(HistoryTest, RecordsOnlyFinishedGamesAndRestoresPositions) {
    Game game({Mode::Local, Level::Easy, Mark::X});
    EXPECT_EQ(std::nullopt, makeRecord(game, 0));
    for (const int cell : {1, 4, 2, 5, 3}) {
        ASSERT_EQ(PlayError::None, game.playHuman(cell));
    }
    EXPECT_FALSE(game.canUndo());

    const auto record = makeRecord(game, 1797130800);
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(Result::XWins, record->result);

    const auto middle = restoreRound(*record, 3);
    ASSERT_TRUE(middle.has_value());
    EXPECT_EQ(Result::Playing, middle->state().result);
    EXPECT_EQ(Mark::O, middle->board().at(4));
    EXPECT_TRUE(middle->board().free(3));

    const auto end = restoreRound(*record, record->moves.size());
    ASSERT_TRUE(end.has_value());
    const Line winningLine{1, 2, 3};
    EXPECT_EQ(winningLine, end->state().line);
}

TEST(HistoryTest, LimitsRecentGamesAndSavesScore) {
    Game game({Mode::Local, Level::Easy, Mark::X});
    for (const int cell : {1, 4, 2, 5, 3}) {
        ASSERT_EQ(PlayError::None, game.playHuman(cell));
    }
    auto record = makeRecord(game, 1797130800);
    ASSERT_TRUE(record.has_value());

    Archive archive;
    for (int i = 0; i < 32; ++i) {
        ++record->finished;
        addRecord(archive, *record);
    }
    EXPECT_EQ(Archive::limit, archive.recent.size());
    EXPECT_EQ(32u, archive.score.x);

    const auto directory = std::filesystem::temp_directory_path() /
        ("tictactoe-test-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(directory));
    const auto path = directory / "nested" / "history.txt";
    HistoryStore store(path);
    EXPECT_EQ(LoadError::None, store.load().error);
    EXPECT_TRUE(store.save(archive));

    const auto reloaded = store.load();
    EXPECT_EQ(LoadError::None, reloaded.error);
    EXPECT_EQ(32u, reloaded.archive.score.x);
    EXPECT_EQ(Archive::limit, reloaded.archive.recent.size());
    if (!reloaded.archive.recent.empty()) {
        EXPECT_EQ(record->finished, reloaded.archive.recent.front().finished);
    }

    {
        std::ofstream corrupt(path);
        corrupt << "TICTACTOE-1\n1 0 0 1\n1 0 1 1 0 5 1 4 2 5 2\n";
    }
    EXPECT_EQ(LoadError::Invalid, store.load().error);
    std::filesystem::remove_all(directory);
}

}
