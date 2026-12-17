#include "terminal.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <sstream>

using namespace ttt::console;

namespace {

std::string session(std::string input, Options options = {},
                    Capabilities display = {false, false, false, 80}) {
    std::istringstream in(std::move(input));
    std::ostringstream out;
    Session game(in, out, display, options);
    game.run();
    return out.str();
}

void expectContains(const std::string& value, std::string_view expected) {
    EXPECT_NE(std::string::npos, value.find(expected)) << "Ожидался текст: " << expected;
}

TEST(ConsoleTest, LocalGameHandlesInputUndoAndReplay) {
    Options options;
    options.save = false;
    const auto text = session("x\n1\n10\n8\nu\n1\n1\n4\n2\n5\n3\nm\n3\n1\np\nf\nl\nh\nm\n0\n",
                              options);
    expectContains(text, "Выберите пункт меню от 0 до 3.");
    expectContains(text, "Номер клетки должен быть от 1 до 9.");
    expectContains(text, "Клетка занята.");
    expectContains(text, "Ход отменён.");
    expectContains(text, "Победа X");
    expectContains(text, "Линия победы: 1 · 2 · 3");
    expectContains(text, "Ход 4 из 5");
    expectContains(text, "Ход 0 из 5");
    expectContains(text, "Ход 5 из 5");
    expectContains(text, "Партий 1");
    EXPECT_EQ(std::string::npos, text.find("\x1b["));
    expectContains(text, "[X]");
    expectContains(text, "До встречи!");
}

TEST(ConsoleTest, ExpertComputerPlaysToDraw) {
    Options options;
    options.save = false;
    const auto text = session("2\n3\n2\n1\n7\n6\n2\nm\n3\n0\n", options);
    expectContains(text, "Компьютер выбрал клетку 5.");
    expectContains(text, "Компьютер выбрал клетку 8.");
    expectContains(text, "Ничья");
    expectContains(text, "Ничьи 1");
}

TEST(ConsoleTest, HistoryPersistsAndPaginates) {
    Options options;
    const auto directory = std::filesystem::temp_directory_path() /
        ("tictactoe-console-test-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(directory));
    options.archive = directory / "history.txt";
    std::string play = "1\n";
    for (int i = 0; i < 7; ++i) {
        play += "1\n4\n2\n5\n3\nr\n";
    }
    const auto first = session(play, options);
    expectContains(first, "Партий 7");
    const auto second = session("3\nn\n7\np\nh\np\nm\n0\n", options);
    expectContains(second, "Страница 2 из 2");
    expectContains(second, "Ход 4 из 5");
    expectContains(second, "Страница 1 из 2");
    expectContains(second, "Партий 7");

    {
        std::ofstream corrupt(options.archive);
        corrupt << "broken";
    }
    const auto invalid = session("1\n1\n4\n2\n5\n3\n0\n", options);
    expectContains(invalid, "История недоступна.");
    std::ifstream saved(options.archive);
    std::string content;
    saved >> content;
    EXPECT_EQ("broken", content);
    std::filesystem::remove_all(directory);
}

TEST(ConsoleTest, UsesColorAndUnicodeWhenAvailable) {
    Options options;
    options.save = false;
    const auto screen = session("1\n1\n4\n2\n5\n3\nq\n", options, {true, true, true, 80});
    expectContains(screen, "\x1b[2J\x1b[H");
    expectContains(screen, "╳");
    expectContains(screen, "╭─╮");
    expectContains(screen, "\x1b[38;5;231;48;5;60m");
}

}
