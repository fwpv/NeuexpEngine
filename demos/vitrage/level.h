#pragma once

#include "types.h"

#include "core/resources.h"

#include <string>
#include <string_view>
#include <vector>

namespace Vitrage
{
struct LevelBlock
{
    // Индексы от левого верхнего угла сетки блоков.
    int column = 0;
    int row = 0;
    BlockKind kind = BlockKind::Crystal;
};

struct LevelData
{
    int number = 0;
    float ballSpeed = 0;
    // Разобранные блоки в порядке строк и столбцов.
    std::vector<LevelBlock> blocks;
};

inline std::string levelNameKey(int number)
{
    return "level" + std::to_string(number) + ".name";
}

// Уровни читаются из простого текстового файла:
// level N / speed X / rows / строки раскладки / end. Проверяются ширина,
// допустимые символы, наличие разрушаемых блоков и последовательность номеров.
class LevelSet
{
public:
    bool load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error);
    // Разбор текста без обращения к файлам; при ошибке набор не меняется.
    bool parse(std::string_view text, NeuexpEngine::ResourceError& error);

    const std::vector<LevelData>& levels() const { return levelList; }
    const LevelData* find(int number) const;

private:
    std::vector<LevelData> levelList;
};
}
