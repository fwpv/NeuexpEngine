#include "types.h"

#include <cstddef>
#include <string>

namespace Vitrage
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

std::string twoDigits(int value)
{
    return (value < 10 ? "0" : "") + std::to_string(value);
}

std::string formatNumber(int value)
{
    std::string digits = std::to_string(value);
    for (int position = static_cast<int>(digits.size()) - 3; position > 0; position -= 3) {
        digits.insert(static_cast<std::size_t>(position), 1, ' ');
    }
    return digits;
}
}
