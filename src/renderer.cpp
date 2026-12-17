#include "terminal.hpp"

#include <algorithm>
#include <array>
#include <ctime>
#include <iomanip>
#include <ostream>
#include <sstream>

namespace ttt::console {
namespace {

// считает кодовые точки в строке UTF-8
std::size_t textWidth(std::string_view value) {
    return static_cast<std::size_t>(std::count_if(value.begin(), value.end(), [](unsigned char ch) {
        return (ch & 0xC0) != 0x80;
    }));
}

// добавляет пробелы, чтобы текст оказался посередине строки заданной ширины
std::string center(std::string_view value, std::size_t width) {
    const auto size = textWidth(value);
    if (size >= width) {
        return std::string(value);
    }
    const auto pad = width - size;
    return std::string(pad / 2, ' ') + std::string(value) + std::string(pad - pad / 2, ' ');
}

// повторяет строку нужное число раз
std::string repeat(std::string_view value, std::size_t count) {
    std::string result;
    result.reserve(value.size() * count);
    for (std::size_t i = 0; i < count; ++i) {
        result += value;
    }
    return result;
}

// превращает время из записи о партии в короткую подпись
std::string stamp(std::time_t time) {
    const auto* local = std::localtime(&time);
    if (!local) {
        return {};
    }
    std::ostringstream result;
    result << std::put_time(local, "%d.%m %H:%M");
    return result.str();
}

// собирает описание режима
std::string modeDetails(const Settings& settings) {
    std::string result = std::string(modeName(settings.mode));
    if (settings.mode == Mode::Solo) {
        result += " / ";
        result += levelName(settings.level);
        result += " / вы за ";
        result += symbol(settings.human);
    }
    return result;
}

// выбирает стиль для символа
Tone markTone(Mark mark) {
    return mark == Mark::X ? Tone::X : mark == Mark::O ? Tone::O : Tone::Muted;
}

// переводит стиль в ANSI-код
std::string_view colorCode(Tone tone) {
    switch (tone) {
        case Tone::Muted: return "38;5;245";
        case Tone::Accent: return "1;38;5;141";
        case Tone::X: return "38;5;141";
        case Tone::O: return "38;5;42";
        case Tone::Warning: return "1;38;5;208";
        case Tone::Banner: return "1;38;5;231;48;5;60";
        case Tone::XCell: return "38;5;231;48;5;60";
        case Tone::OCell: return "38;5;231;48;5;29";
    }
    return "";
}

// возвращает текст для одной строки внутри клетки
std::string cellArt(Mark mark, int stripe, int number, bool winning, bool unicode) {
    if (mark == Mark::Empty) {
        return stripe == 1 ? std::to_string(number) : "";
    }
    if (!unicode) {
        const auto token = std::string(1, symbol(mark));
        return stripe != 1 ? "" : winning ? "[" + token + "]" : token;
    }
    constexpr std::array<std::string_view, 3> cross{"╲ ╱", " ╳ ", "╱ ╲"};
    constexpr std::array<std::string_view, 3> ring{"╭─╮", "│ │", "╰─╯"};
    const auto i = static_cast<std::size_t>(stripe);
    return std::string(mark == Mark::X ? cross[i] : ring[i]);
}

} 

// запоминает поток вывода и возможности терминала
Renderer::Renderer(std::ostream& out, Capabilities features)
    : out_(out), features_(features) {}

std::string Renderer::paint(std::string_view value, Tone tone) const {
    const auto code = colorCode(tone);
    if (!features_.color || code.empty()) {
        return std::string(value);
    }
    return "\x1b[" + std::string(code) + "m" + std::string(value) + "\x1b[0m";
}

// рисует шапку
void Renderer::heading(std::string_view context, std::string_view title,
                       std::string_view detail) {
    if (features_.clear) {
        out_ << "\x1b[2J\x1b[H";
    }
    out_ << '\n' << "  " << paint(center("КРЕСТИКИ-НОЛИКИ", 22), Tone::Banner);
    if (!context.empty()) {
        out_ << "  " << paint(context, Tone::Muted);
    }
    out_ << "\n\n  " << paint(title, Tone::Accent) << '\n';
    if (!detail.empty()) {
        out_ << "  " << detail << '\n';
    }
    rule();
}

// выводит один пункт меню
void Renderer::row(std::string_view key, std::string_view name, std::string_view detail) {
    std::string keyLabel = "[" + std::string(key) + "]";
    out_ << "  " << paint(center(keyLabel, 5), Tone::Accent) << "  " << name;
    if (!detail.empty() && features_.width >= 60) {
        out_ << "  " << paint(detail, Tone::Muted);
    }
    out_ << '\n';
}

// рисует горизонтальную линию
void Renderer::rule() {
    const auto width = static_cast<std::size_t>(std::clamp(features_.width, 33u, 57u) - 4);
    out_ << "  " << paint(repeat(features_.unicode ? "─" : "-", width), Tone::Muted) << '\n';
}

// выводит предупреждение
void Renderer::notice(std::string_view message) {
    if (!message.empty()) {
        out_ << "  " << paint(message, Tone::Warning) << '\n';
    }
}

// добавляет пустую строку между частями экрана
void Renderer::spacer() {
    out_ << '\n';
}

// выводит победы, ничьи и общее число партий
void Renderer::scoreline(const Score& score) {
    out_ << "  " << paint("X", Tone::X) << ' ' << score.x
         << "     " << paint("O", Tone::O) << ' ' << score.o
         << "     Ничьи " << score.draws << "     Партий " << score.total() << '\n';
}

// получает текущую партию round и рисует поле 3 × 3 в терминале
void Renderer::board(const Round& round) {
    const bool unicode = features_.unicode;
    const auto width = unicode ? 7u : 5u;
    const auto bar = unicode ? "│" : "|";
    const auto edge = paint(bar, Tone::Muted);
    const auto segment = repeat(unicode ? "─" : "-", width);
    const auto line = [&](std::string_view left, std::string_view join, std::string_view right) {
        out_ << "      " << paint(std::string(left) + segment + std::string(join) + segment +
                               std::string(join) + segment + std::string(right), Tone::Muted)
             << '\n';
    };

    line(unicode ? "╭" : "+", unicode ? "┬" : "+", unicode ? "╮" : "+");
    for (int row = 0; row < 3; ++row) {
        for (int stripe = unicode ? 0 : 1; stripe <= (unicode ? 2 : 1); ++stripe) {
            out_ << "      " << edge;
            for (int column = 1; column <= 3; ++column) {
                const int number = row * 3 + column;
                const auto mark = round.board().at(number);
                const auto& winLine = round.state().line;
                const bool win = winLine &&
                    std::find(winLine->begin(), winLine->end(), number) != winLine->end();
                const auto tone = win ? (mark == Mark::X ? Tone::XCell : Tone::OCell) : markTone(mark);
                out_ << paint(center(cellArt(mark, stripe, number, win, unicode), width), tone)
                     << edge;
            }
            out_ << '\n';
        }
        if (row < 2) {
            line(unicode ? "├" : "+", unicode ? "┼" : "+", unicode ? "┤" : "+");
        }
    }
    line(unicode ? "╰" : "+", unicode ? "┴" : "+", unicode ? "╯" : "+");
    if (const auto& winLine = round.state().line) {
        out_ << "  " << paint("Линия победы: ", Tone::Accent)
             << (*winLine)[0] << " · " << (*winLine)[1] << " · " << (*winLine)[2] << '\n';
    }
}

// показывает главное меню
void Renderer::home(const Score& score, std::string_view warning) {
    heading("Главное меню", "Выберите режим",
            "Соберите три своих символа подряд. X ходят первыми.");
    row("1", "Вдвоём", "двое игроков за одним компьютером");
    row("2", "С компьютером", "выбор сложности и символа");
    row("3", "История партий");
    row("0", "Выход");
    spacer();
    scoreline(score);
    notice(warning);
}

// показывает три уровня сложности и короткие пояснения к ним
void Renderer::chooseLevel(std::string_view warning) {
    heading("Настройки партии", "Сложность");
    row("1", "Лёгкий", "случайный свободный ход");
    row("2", "Тактика", "победа или блокирование угрозы за один ход");
    row("3", "Minimax", "поиск до конца партии");
    row("0", "В главное меню");
    notice(warning);
}

// показывает выбранную сложность и предлагает играть за X или O
void Renderer::chooseMark(Level level, std::string_view warning) {
    heading("Настройки партии", "Ваш символ", levelName(level));
    row("1", "X", "вы ходите первым");
    row("2", "O", "первым ходит компьютер");
    row("0", "К выбору сложности");
    notice(warning);
}

// собирает весь экран текущей партии
void Renderer::play(const Game& game, const Score& score, std::string_view message, bool warning) {
    const auto& round = game.round();
    const auto result = round.state().result;
    const bool finished = result != Result::Playing;
    const auto status = finished ? std::string(resultName(result))
                      : std::string("Ход ") + symbol(round.turn());
    heading("Партия", status, modeDetails(game.settings()));
    board(round);
    spacer();
    if (finished) {
        scoreline(score);
    }
    if (!message.empty()) {
        if (warning) {
            notice(message);
        } else {
            out_ << "  " << paint(message, Tone::Accent) << '\n';
        }
    }
    if (finished) {
        row("r", "Ещё партия");
    } else {
        row("1–9", "Ход в свободную клетку");
        row("u", "Отменить ход");
        row("r", "Начать заново");
    }
    row("m", "В меню");
    row("q", "Выход");
}

// показывает общий счёт и текущую страницу истории
void Renderer::history(const Archive& archive, std::size_t page, std::size_t pageSize,
                       std::string_view warning) {
    heading("Архив", "История партий");
    scoreline(archive.score);
    spacer();
    if (archive.recent.empty()) {
        out_ << "  Здесь появятся сыгранные партии.\n";
    } else {
        const auto first = page * pageSize;
        const auto end = std::min(first + pageSize, archive.recent.size());
        for (auto index = first; index < end; ++index) {
            const auto& record = archive.recent[index];
            out_ << "  " << paint(center(std::to_string(index + 1), 4), Tone::Accent) << "  "
                 << paint(resultName(record.result), markTone(winningMark(record.result)))
                 << "   " << modeName(record.settings.mode);
            if (features_.width >= 58) {
                out_ << "   " << paint(stamp(record.finished), Tone::Muted);
            }
            out_ << '\n';
        }
        const auto total = (archive.recent.size() + pageSize - 1) / pageSize;
        out_ << "  Страница " << page + 1 << " из " << total << "\n\n";
        row("№", "Открыть партию для повтора");
        if (page > 0) {
            row("p", "Предыдущая страница");
        }
        if (page + 1 < total) {
            row("n", "Следующая страница");
        }
    }
    row("m", "В меню");
    notice(warning);
}

// показывает поле на выбранном ходу
void Renderer::replay(const Record& record, const Round& round, std::size_t count,
                      std::string_view warning) {
    heading("Повтор", resultName(record.result), modeDetails(record.settings));
    out_ << "  Ход " << count << " из " << record.moves.size() << '\n';
    board(round);
    spacer();
    if (count > 0) {
        row("p", "На ход назад");
        row("f", "К началу партии");
    }
    if (count < record.moves.size()) {
        row("n", "На ход вперёд");
        row("l", "К концу партии");
    }
    row("h", "К истории");
    row("m", "В меню");
    notice(warning);
}

// выводит приглашение
void Renderer::prompt(std::string_view name) {
    spacer();
    out_ << "  " << paint(name, Tone::Accent) << " › " << std::flush;
}

void Renderer::farewell() {
    out_ << "\n  До встречи!\n";
}

} 