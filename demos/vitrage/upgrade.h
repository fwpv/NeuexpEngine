#pragma once

#include "core/math2d.h"

namespace Vitrage
{
constexpr float EffectWideSeconds = 14;
constexpr float EffectLaserSeconds = 12;
constexpr float EffectSlowSeconds = 10;
constexpr float EffectShieldSeconds = 15;
constexpr float MaximumEffectSeconds = 26;
constexpr float SlowScale = 0.72F;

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
}
