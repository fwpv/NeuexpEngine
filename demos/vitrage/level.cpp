#include "level.h"

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Vitrage
{
namespace
{
bool blockFromSymbol(char symbol, BlockKind& kind)
{
    switch (symbol) {
    case 'a':
        kind = BlockKind::Crystal;
        return true;
    case 'b':
        kind = BlockKind::Hard;
        return true;
    case 'c':
        kind = BlockKind::Core;
        return true;
    case 'x':
        kind = BlockKind::Explosive;
        return true;
    case 'g':
        kind = BlockKind::Gift;
        return true;
    case '#':
        kind = BlockKind::Anchor;
        return true;
    default:
        return false;
    }
}

constexpr float MinimumBallSpeed = 300;
constexpr char LevelsFile[] = "vitrage/levels.txt";

std::string_view trim(std::string_view text)
{
    std::size_t begin = 0;
    while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t')) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool skipLine(std::string_view line)
{
    const std::string_view value = trim(line);
    return value.empty() || value.rfind("//", 0) == 0 || value.rfind("#", 0) == 0;
}

bool parseInt(std::string_view text, int& value)
{
    const std::string copy(text);
    char* end = nullptr;
    const long parsed = std::strtol(copy.c_str(), &end, 10);
    if (end == copy.c_str() || *end != '\0' || parsed < 0 || parsed > 100000) {
        return false;
    }
    value = static_cast<int>(parsed);
    return true;
}

bool parseFloat(std::string_view text, float& value)
{
    const std::string copy(text);
    char* end = nullptr;
    const float parsed = std::strtof(copy.c_str(), &end);
    if (end == copy.c_str() || *end != '\0' || !std::isfinite(parsed)) {
        return false;
    }
    value = parsed;
    return true;
}
}

std::string levelNameKey(int number)
{
    return "level" + std::to_string(number) + ".name";
}

bool LevelSet::load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error)
{
    std::string text;
    if (!files.readText(LevelsFile, text, error)) {
        return false;
    }
    return parse(text, error);
}

bool LevelSet::parse(std::string_view text, NeuexpEngine::ResourceError& error)
{
    std::vector<std::string_view> lines;
    std::size_t begin = 0;
    while (begin <= text.size()) {
        const std::size_t end = text.find('\n', begin);
        std::string_view line = end == std::string_view::npos
            ? text.substr(begin) : text.substr(begin, end - begin);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        lines.push_back(line);
        if (end == std::string_view::npos) {
            break;
        }
        begin = end + 1;
    }

    std::vector<LevelData> loaded;
    std::size_t index = 0;
    auto fail = [&error](const std::string& message) {
        error = {NeuexpEngine::ResourceErrorCode::InvalidImage, message};
        return false;
    };

    while (index < lines.size()) {
        if (skipLine(lines[index])) {
            ++index;
            continue;
        }

        const std::size_t headerLine = index + 1;
        const std::string_view header = trim(lines[index]);
        int number = 0;
        constexpr std::string_view LevelPrefix = "level ";
        if (header.rfind(LevelPrefix, 0) != 0
            || !parseInt(header.substr(LevelPrefix.size()), number)) {
            return fail("Levels file, line " + std::to_string(headerLine)
                + ": expected 'level N'.");
        }
        if (number != static_cast<int>(loaded.size()) + 1 || number > LevelCount) {
            return fail("Levels file, line " + std::to_string(headerLine)
                + ": level numbers must run from 1 to " + std::to_string(LevelCount) + ".");
        }
        ++index;

        while (index < lines.size() && skipLine(lines[index])) {
            ++index;
        }
        if (index >= lines.size()) {
            return fail("Levels file: level " + std::to_string(number) + " has no speed.");
        }
        const std::size_t speedLine = index + 1;
        const std::string_view speedText = trim(lines[index]);
        constexpr std::string_view SpeedPrefix = "speed ";
        float speed = 0;
        if (speedText.rfind(SpeedPrefix, 0) != 0
            || !parseFloat(speedText.substr(SpeedPrefix.size()), speed)) {
            return fail("Levels file, line " + std::to_string(speedLine)
                + ": expected 'speed X' for level " + std::to_string(number) + ".");
        }
        if (speed < MinimumBallSpeed || speed > MaxBallSpeed) {
            return fail("Levels file, line " + std::to_string(speedLine)
                + ": ball speed is outside the supported range for level "
                + std::to_string(number) + ".");
        }
        ++index;

        while (index < lines.size() && skipLine(lines[index])) {
            ++index;
        }
        if (index >= lines.size() || trim(lines[index]) != "rows") {
            return fail("Levels file: level " + std::to_string(number) + " has no 'rows' line.");
        }
        ++index;

        LevelData level;
        level.number = number;
        level.ballSpeed = speed;
        bool finished = false;
        int destructible = 0;
        int rowIndex = 0;
        while (index < lines.size()) {
            const std::string_view row = lines[index];
            if (row == "end") {
                finished = true;
                ++index;
                break;
            }
            if (row.size() != static_cast<std::size_t>(BlockColumns)) {
                return fail("Levels file, line " + std::to_string(index + 1)
                    + ": every layout row must contain exactly " + std::to_string(BlockColumns)
                    + " cells.");
            }
            for (std::size_t column = 0; column < row.size(); ++column) {
                const char symbol = row[column];
                if (symbol == '.') {
                    continue;
                }
                BlockKind kind = BlockKind::Crystal;
                if (!blockFromSymbol(symbol, kind)) {
                    return fail("Levels file, line " + std::to_string(index + 1)
                        + ": unknown block symbol '" + std::string(1, symbol) + "'.");
                }
                level.blocks.push_back(LevelBlock{static_cast<int>(column), rowIndex, kind});
                if (blockIsDestructible(kind)) {
                    ++destructible;
                }
            }
            ++rowIndex;
            if (rowIndex > MaxBlockRows) {
                return fail("Levels file: level " + std::to_string(number) + " has more than "
                    + std::to_string(MaxBlockRows) + " rows.");
            }
            ++index;
        }
        if (!finished) {
            return fail("Levels file: level " + std::to_string(number) + " has no 'end' line.");
        }
        if (rowIndex == 0) {
            return fail("Levels file: level " + std::to_string(number) + " has no layout.");
        }
        if (destructible == 0) {
            return fail("Levels file: level " + std::to_string(number)
                + " has no destructible blocks.");
        }
        loaded.push_back(std::move(level));
    }

    if (loaded.size() != static_cast<std::size_t>(LevelCount)) {
        return fail("Levels file must define exactly " + std::to_string(LevelCount)
            + " levels; found " + std::to_string(loaded.size()) + ".");
    }
    error = {};
    levelList = std::move(loaded);
    return true;
}

const LevelData* LevelSet::find(int number) const
{
    for (const LevelData& level : levelList) {
        if (level.number == number) {
            return &level;
        }
    }
    return nullptr;
}
}
