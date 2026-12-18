#pragma once

#include "core/math2d.h"

#include <string>

namespace Vitrage
{
constexpr int LevelCount = 10;

// Опорная система координат мира и интерфейса. Камера вписывает её в окно,
// поэтому поле и HUD сохраняют взаимное расположение при любом размере окна.
constexpr float ReferenceWidth = 1280;
constexpr float ReferenceHeight = 720;

// Палитра светлой ретро-темы: бумага, тёмные чернила и тёплые акценты.
namespace Theme
{
constexpr NeuexpEngine::Color Ink{0.173F, 0.141F, 0.220F, 1};
constexpr NeuexpEngine::Color InkSoft{0.300F, 0.220F, 0.180F, 1};
constexpr NeuexpEngine::Color Paper{0.980F, 0.953F, 0.886F, 1};
constexpr NeuexpEngine::Color PaperShade{0.910F, 0.851F, 0.733F, 1};
constexpr NeuexpEngine::Color Vermilion{0.847F, 0.298F, 0.180F, 1};
constexpr NeuexpEngine::Color Teal{0.120F, 0.490F, 0.480F, 1};
constexpr NeuexpEngine::Color Plum{0.660F, 0.200F, 0.450F, 1};
constexpr NeuexpEngine::Color Ochre{0.500F, 0.270F, 0.020F, 1};
}

constexpr float FieldLeft = 240;
constexpr float FieldTop = 90;
constexpr float FieldRight = 1040;
constexpr float FieldBottom = 690;

// Внутренняя область, ограниченная стенами поля.
constexpr float InteriorLeft = 260;
constexpr float InteriorRight = 1020;
constexpr float InteriorTop = 110;
constexpr float InteriorBottom = 670;

constexpr int BlockColumns = 12;
constexpr int MaxBlockRows = 12;
constexpr float BlockCellWidth = 60;
constexpr float BlockCellHeight = 30;
constexpr float BlockWidth = 56;
constexpr float BlockHeight = 26;
constexpr float BlockGridLeft = 280;
constexpr float BlockGridTop = 118;

constexpr float PaddleY = 648;
constexpr float PaddleBaseWidth = 118;
constexpr float PaddleHeight = 16;
constexpr float PaddleWideScale = 1.5F;

constexpr float BallRadius = 7;
constexpr float MaxBallSpeed = 780;
constexpr float ExplosionRadius = 88;

constexpr int StartingLives = 3;
constexpr int MaximumLives = 5;

constexpr float EffectWideSeconds = 14;
constexpr float EffectLaserSeconds = 12;
constexpr float EffectSlowSeconds = 10;
constexpr float EffectShieldSeconds = 15;
constexpr float MaximumEffectSeconds = 26;
constexpr float SlowScale = 0.72F;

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

bool blockFromSymbol(char symbol, BlockKind& kind);

enum class UpgradeKind
{
    Wide,
    Laser,
    Multiball,
    Slow,
    Shield,
    Life,
    Count
};

constexpr int UpgradeKindCount = static_cast<int>(UpgradeKind::Count);

constexpr const char* upgradeNameKey(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return "powerup.wide";
    case UpgradeKind::Laser:
        return "powerup.laser";
    case UpgradeKind::Multiball:
        return "powerup.multiball";
    case UpgradeKind::Slow:
        return "powerup.slow";
    case UpgradeKind::Shield:
        return "powerup.shield";
    case UpgradeKind::Life:
        return "powerup.life";
    case UpgradeKind::Count:
        break;
    }
    return "powerup.wide";
}

constexpr NeuexpEngine::Color upgradeColor(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return {0.120F, 0.490F, 0.480F, 1};
    case UpgradeKind::Laser:
        return {0.660F, 0.200F, 0.450F, 1};
    case UpgradeKind::Multiball:
        return {0.680F, 0.420F, 0.080F, 1};
    case UpgradeKind::Slow:
        return {0.220F, 0.330F, 0.620F, 1};
    case UpgradeKind::Shield:
        return {0.120F, 0.480F, 0.340F, 1};
    case UpgradeKind::Life:
        return {0.700F, 0.220F, 0.320F, 1};
    case UpgradeKind::Count:
        break;
    }
    return {1, 1, 1, 1};
}

constexpr float upgradeDuration(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return EffectWideSeconds;
    case UpgradeKind::Laser:
        return EffectLaserSeconds;
    case UpgradeKind::Slow:
        return EffectSlowSeconds;
    case UpgradeKind::Shield:
        return EffectShieldSeconds;
    case UpgradeKind::Multiball:
    case UpgradeKind::Life:
    case UpgradeKind::Count:
        return 0;
    }
    return 0;
}

enum class SoundId
{
    Paddle,
    BlockHit,
    BlockBreak,
    Explode,
    Laser,
    Drop,
    PowerUp,
    BallLost,
    Shield,
    LevelClear,
    LevelFail,
    Victory,
    UiClick,
    Count
};

constexpr int SoundCount = static_cast<int>(SoundId::Count);

std::string twoDigits(int value);
std::string formatNumber(int value);

enum class LevelOutcome
{
    Playing,
    Cleared,
    Lost
};
}
