#pragma once

#include "core/resources.h"

#include <string>
#include <string_view>
#include <vector>

namespace Vitrage
{
constexpr int LevelCount = 10;
constexpr int BlockColumns = 12;
constexpr int MaxBlockRows = 12;
constexpr float MaxBallSpeed = 780;

enum class BlockKind
{
    Crystal,
    Hard,
    Core,
    Explosive,
    Gift,
    Anchor
};

constexpr int blockHitPoints(BlockKind kind)
{
    switch (kind) {
    case BlockKind::Crystal:
        return 1;
    case BlockKind::Hard:
        return 2;
    case BlockKind::Core:
        return 3;
    case BlockKind::Explosive:
        return 1;
    case BlockKind::Gift:
        return 1;
    case BlockKind::Anchor:
        return 0;
    }
    return 0;
}

constexpr int blockScore(BlockKind kind)
{
    switch (kind) {
    case BlockKind::Crystal:
        return 100;
    case BlockKind::Hard:
        return 80;
    case BlockKind::Core:
        return 90;
    case BlockKind::Explosive:
        return 120;
    case BlockKind::Gift:
        return 100;
    case BlockKind::Anchor:
        return 0;
    }
    return 0;
}

constexpr bool blockIsDestructible(BlockKind kind)
{
    return kind != BlockKind::Anchor;
}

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

std::string levelNameKey(int number);

// Уровни читаются из простого текстового файла:
// level N / speed X / rows / строки раскладки / end. Проверяются ширина,
// допустимые символы, наличие разрушаемых блоков и последовательность номеров.
class LevelSet
{
public:
    bool load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error);
    // Разбор текста без обращения к файлам; при ошибке набор не меняется.
    bool parse(std::string_view text, NeuexpEngine::ResourceError& error);

    const LevelData* find(int number) const;

private:
    std::vector<LevelData> levelList;
};
}
