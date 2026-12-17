#include "game.hpp"
#include <algorithm>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace ttt {
namespace {

constexpr auto signature = "TICTACTOE-1";
constexpr std::uint64_t scoreLimit = 1'000'000'000;

template<typename Enum>

// проверяет, допустимо ли число, и переводит его обратно в значение перечисления
bool decode(int number, int max, Enum& value) {
    if (number < 0 || number > max) {
        return false;
    }
    value = static_cast<Enum>(number);
    return true;
}

// читает из файла одну завершённую партию и заполняет объект Record
bool readRecord(std::istream& in, Record& record) {
    int mode, level, mark, result;
    long long date;
    int count;
    if (!(in >> mode >> level >> mark >> result >> date >> count) ||
        date < 0 || date > std::numeric_limits<std::time_t>::max() ||
        count < 5 || count > 9 ||
        !decode(mode, 1, record.settings.mode) ||
        !decode(level, 2, record.settings.level) ||
        !decode(mark, 2, record.settings.human) ||
        !decode(result, 3, record.result) ||
        record.settings.human == Mark::Empty || record.result == Result::Playing) {
        return false;
    }
    record.finished = static_cast<std::time_t>(date);
    for (int i = 0; i < count; ++i) {
        int cell;
        if (!(in >> cell) || cell < 1 || cell > 9) {
            return false;
        }
        record.moves.push_back({cell, i % 2 == 0 ? Mark::X : Mark::O});
    }
    return restoreRound(record, record.moves.size()).has_value();
}

// загружает всю историю, вызывая readRecord() для каждой партии
bool readArchive(std::istream& in, Archive& archive) {
    std::string header;
    std::size_t count;
    if (!(in >> header >> archive.score.x >> archive.score.o >> archive.score.draws >> count) ||
        header != signature || count > Archive::limit ||
        archive.score.x > scoreLimit || archive.score.o > scoreLimit ||
        archive.score.draws > scoreLimit) {
        return false;
    }
    Score recorded;
    for (std::size_t i = 0; i < count; ++i) {
        Record record{};
        if (!readRecord(in, record)) {
            return false;
        }
        recorded.add(record.result);
        archive.recent.push_back(std::move(record));
    }
    in >> std::ws;
    return in.eof() && !in.bad() &&
           recorded.x <= archive.score.x && recorded.o <= archive.score.o &&
           recorded.draws <= archive.score.draws &&
           count == std::min<std::uint64_t>(archive.score.total(), Archive::limit);
}

// записывает счёт и историю в текстовом формате, который умеет читать readArchive()
void writeArchive(std::ostream& out, const Archive& archive) {
    out << signature << '\n'
        << archive.score.x << ' ' << archive.score.o << ' ' << archive.score.draws
        << ' ' << archive.recent.size() << '\n';
    for (const auto& record : archive.recent) {
        out << static_cast<int>(record.settings.mode) << ' '
            << static_cast<int>(record.settings.level) << ' '
            << static_cast<int>(record.settings.human) << ' '
            << static_cast<int>(record.result) << ' '
            << record.finished << ' ' << record.moves.size();
        for (const auto& move : record.moves) {
            out << ' ' << move.cell;
        }
        out << '\n';
    }
}

} 

HistoryStore::HistoryStore(std::filesystem::path path) : path_(std::move(path)) {}

// загружает историю при запуске игры
LoadedArchive HistoryStore::load() const {
    std::error_code error;
    if (!std::filesystem::exists(path_, error)) {
        return {{}, error ? LoadError::Unreadable : LoadError::None};
    }
    std::ifstream in(path_);
    if (!in) {
        return {{}, LoadError::Unreadable};
    }
    Archive archive;
    if (!readArchive(in, archive)) {
        return {{}, LoadError::Invalid};
    }
    return {std::move(archive), LoadError::None};
}

// сохраняет общий счёт и историю после завершения партии
bool HistoryStore::save(const Archive& archive) const {
    std::error_code error;
    const auto directory = path_.parent_path();
    if (!directory.empty()) {
        std::filesystem::create_directories(directory, error);
        if (error) {
            return false;
        }
    }
    auto scratch = path_;
    scratch += ".tmp";
    {
        std::ofstream out(scratch, std::ios::trunc);
        if (!out) {
            return false;
        }
        writeArchive(out, archive);
        out.close();
        if (!out) {
            std::filesystem::remove(scratch, error);
            return false;
        }
    }
    std::filesystem::rename(scratch, path_, error);
    if (error) {
        std::filesystem::remove(scratch, error);
        return false;
    }
    return true;
}

} 