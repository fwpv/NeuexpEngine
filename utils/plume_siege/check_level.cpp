// Автоматическая headless-проверка 3 уровней и физики Amber Siege без создания окна.
// Проверяет: устойчивость конструкций всех 3 уровней в покое, оба вида насекомых и их способности
// (рывок шершня и раскрутку по часовой стрелке + дальний полёт бронежука),
// привязку земли к координатам мира при прокрутке и проходимость каждого уровня.
#include "core/resources.h"
#include "entities.h"
#include "world.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

namespace
{
constexpr float Step = 1.0F / 60.0F;
int failures = 0;

void require(bool condition, const std::string& message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void stepWorld(PlumeSiege::BattleWorld& world, int steps)
{
    for (int i = 0; i < steps; ++i) {
        world.update(Step);
    }
}

void verifyLevelAtRest(const NeuexpEngine::ResourceFiles& files, const PlumeSiege::Assets& assets,
    const std::string& path, int expectedTargets)
{
    NeuexpEngine::ResourceError err;
    PlumeSiege::BattleWorld world;
    require(world.load(files, assets, err, path), "Failed to load " + path + ": " + err.message);
    require(world.remainingBirds() == 5, path + ": must start with 5 flyers.");
    require(world.aliveTargets() == expectedTargets, path + ": unexpected target count.");
    const int startBlocks = world.activeBlocks();
    stepWorld(world, 300);
    std::cout << path << " settle: targets=" << world.aliveTargets()
              << " blocks=" << world.activeBlocks() << "/" << startBlocks
              << " score=" << world.score() << '\n';
    require(world.aliveTargets() == expectedTargets, path + ": structure must not crush targets.");
    require(world.activeBlocks() == startBlocks, path + ": structure must stay intact at rest.");
    require(world.score() == 0, path + ": score must stay 0 before shot.");
}
}

int main()
{
    NeuexpEngine::ResourceFiles files;
    NeuexpEngine::ResourceError err;
    const std::filesystem::path assetsDir = std::filesystem::current_path() / "assets";
    require(files.initialize(err, assetsDir), "Failed to initialize ResourceFiles: " + err.message);

    PlumeSiege::Assets assets;
    // 1. Проверяем все 3 уровня на устойчивость в покое.
    verifyLevelAtRest(files, assets, "plume_siege/level1.txt", 5);
    verifyLevelAtRest(files, assets, "plume_siege/level2.txt", 5);
    verifyLevelAtRest(files, assets, "plume_siege/level3.txt", 5);

    PlumeSiege::BattleWorld world;
    require(world.load(files, assets, err, "plume_siege/level1.txt"), "BattleWorld::load failed: " + err.message);
    const int startBlocks = world.activeBlocks();

    // 1b. Проверяем 30 секунд покоя на уровне 1, 2 и 3 (пауки не укатываются, блоки не ломаются).
    for (const char* path : {"plume_siege/level1.txt", "plume_siege/level2.txt", "plume_siege/level3.txt"}) {
        PlumeSiege::BattleWorld longCheck;
        require(longCheck.load(files, assets, err, path), std::string("Long settle load failed: ") + path);
        const int blocks0 = longCheck.activeBlocks();
        const auto startTargets = longCheck.aliveTargetPositions();
        stepWorld(longCheck, 1800);
        const auto endTargets = longCheck.aliveTargetPositions();
        float maxTargetDrift = 0;
        if (startTargets.size() == endTargets.size()) {
            for (std::size_t idx = 0; idx < startTargets.size(); ++idx) {
                maxTargetDrift = std::max(maxTargetDrift, NeuexpEngine::distance(startTargets[idx], endTargets[idx]));
            }
        }
        std::cout << path << " 30s settle: blocks=" << longCheck.activeBlocks() << "/" << blocks0
                  << " targets=" << longCheck.aliveTargets()
                  << " maxTargetDrift=" << maxTargetDrift << " score=" << longCheck.score() << '\n';
        if (maxTargetDrift >= 2.0F && startTargets.size() == endTargets.size()) {
            for (std::size_t idx = 0; idx < startTargets.size(); ++idx) {
                std::cout << "  target " << idx << " (" << startTargets[idx].x << "," << startTargets[idx].y
                          << ") -> (" << endTargets[idx].x << "," << endTargets[idx].y << ")\n";
            }
        }
        require(longCheck.activeBlocks() == blocks0 && longCheck.aliveTargets() == 5
                && longCheck.score() == 0 && maxTargetDrift < 2.0F,
            std::string(path) + " collapsed or targets rolled during 30s rest.");
    }

    // 2. Первый выстрел: шершень-рывок.
    require(world.currentBird() != nullptr && world.currentBird()->kind() == PlumeSiege::BirdKind::Swift,
        "First unit must be Swift wasp.");
    world.launchWithOffset(NeuexpEngine::Vector2{100, -76});
    stepWorld(world, 20);
    require(world.activateFlightAbility(), "Swift wasp must activate dash ability mid-flight.");
    stepWorld(world, 240);
    std::cout << "After Swift shot: targets=" << world.aliveTargets()
              << " blocks=" << world.activeBlocks() << "/" << startBlocks
              << " score=" << world.score() << '\n';
    require(world.score() > 0, "First shot must score points.");
    require(world.activeBlocks() < startBlocks, "First shot must break blocks.");

    // 3. Проверка второго вида (бронежук-волчок): дальность + раскрутка по часовой стрелке (+angularVelocity),
    // в том числе активация после первого касания конструкции.
    world.reset();
    for (int skip = 0; skip < 2; ++skip) {
        world.launchWithOffset(NeuexpEngine::Vector2{-40, -100});
        stepWorld(world, 360);
    }
    require(world.currentBird() != nullptr && world.currentBird()->kind() == PlumeSiege::BirdKind::Hammer,
        "Third unit must be Hammer beetle.");
    world.launchWithOffset(NeuexpEngine::Vector2{92, -62});
    stepWorld(world, 24);
    require(world.activateFlightAbility(), "Hammer beetle must activate clockwise spin ability.");
    require(world.currentBird() != nullptr && world.currentBird()->isSpinActive(),
        "Hammer beetle spin must be active immediately after activation.");
    require(world.currentBird() != nullptr && world.currentBird()->body().angularVelocity > 15.0F,
        "Clockwise spin ability must apply positive angular velocity.");
    // Через 0.55 секунды раскрутка ещё активна, а через 1.05 секунды — завершена.
    stepWorld(world, 33);
    require(world.currentBird() != nullptr && world.currentBird()->isSpinActive(),
        "Hammer beetle spin must remain active at 0.55 seconds.");
    stepWorld(world, 30);
    require(world.currentBird() == nullptr || !world.currentBird()->isSpinActive(),
        "Hammer beetle spin must stop after 1.0 second.");
    stepWorld(world, 197);
    std::cout << "After Beetle spin shot: targets=" << world.aliveTargets()
              << " blocks=" << world.activeBlocks() << "/" << startBlocks
              << " score=" << world.score() << '\n';
    require(world.score() > 0, "Beetle spin shot must damage the structure.");

    // 4. Проверяем, что при натягивании камера не сдвигается сама, если её сдвинули мышью,
    // и проверяем правила окончания уровня (пауки убиты + птички кончились, или всё разрушено).
    world.reset();
    NeuexpEngine::CameraError camErr;
    require(world.prepareView(1280, 720, camErr), "prepareView failed.");
    const float initialCenterX = world.view().worldBounds.center().x;
    world.beginPan(NeuexpEngine::Vector2{600, 360});
    world.updatePan(NeuexpEngine::Vector2{420, 360});
    world.endPan();
    require(world.prepareView(1280, 720, camErr), "prepareView after pan failed.");
    const float pannedCenterX = world.view().worldBounds.center().x;
    require(pannedCenterX > initialCenterX + 100.0F,
        "Mouse drag panning must shift camera horizontally.");
    require(world.beginPull(NeuexpEngine::Vector2{220, 518}), "beginPull at anchor must succeed.");
    world.updatePull(NeuexpEngine::Vector2{140, 540});
    stepWorld(world, 20);
    require(world.prepareView(1280, 720, camErr), "prepareView during pull failed.");
    require(std::fabs(world.view().worldBounds.center().x - pannedCenterX) < 1.0F,
        "Camera must not auto-pan during bird pull.");
    world.releasePull();
    world.resetCameraToAuto();

    world.reset();
    const std::array<std::pair<NeuexpEngine::Vector2, int>, 5> shots{{
        {{96, -54}, 18},
        {{94, -42}, 18},
        {{96, -34}, 18},
        {{100, -34}, 18},
        {{102, -30}, 16},
    }};
    for (int i = 0; i < 5 && world.phase() == PlumeSiege::MatchPhase::Playing; ++i) {
        while (world.phase() == PlumeSiege::MatchPhase::Playing
               && (!world.currentBird() || world.currentBird()->state() != PlumeSiege::BirdState::Aiming)) {
            stepWorld(world, 30);
        }
        if (world.phase() != PlumeSiege::MatchPhase::Playing) {
            break;
        }
        world.launchWithOffset(shots[static_cast<std::size_t>(i)].first);
        stepWorld(world, shots[static_cast<std::size_t>(i)].second);
        world.activateFlightAbility();
        stepWorld(world, 360);
        std::cout << "  L1 shot " << (i + 1) << ": targets=" << world.aliveTargets()
                  << " blocks=" << world.activeBlocks()
                  << " score=" << world.score() << '\n';
    }
    stepWorld(world, 200);
    require(world.phase() == PlumeSiege::MatchPhase::Won, "Level 1 must be winnable within 5 units.");

    // 5. Проверяем проходимость уровней 2 и 3 через BattleWorld::loadLevel и сценарий поражения.
    require(world.loadLevel(files, "plume_siege/level2.txt", err), "loadLevel 2 failed.");
    const std::array<std::pair<NeuexpEngine::Vector2, int>, 5> shots2{{
        {{94, -52}, 18}, // Swift в верхний левый ярус
        {{94, -36}, 18}, // Hammer низом в левый щит и центральный ящик (x=1070)
        {{90, -28}, 18}, // Swift по цели (940, 558)
        {{96, -24}, 0},  // Hammer низом через (975, 558) к (1022, 558)
        {{102, -32}, 0}, // Hammer в правую цель (1152, 558)
    }};
    for (int i = 0; i < 5 && world.phase() == PlumeSiege::MatchPhase::Playing; ++i) {
        while (world.phase() == PlumeSiege::MatchPhase::Playing
               && (!world.currentBird() || world.currentBird()->state() != PlumeSiege::BirdState::Aiming)) {
            stepWorld(world, 30);
        }
        if (world.phase() != PlumeSiege::MatchPhase::Playing) {
            break;
        }
        world.launchWithOffset(shots2[static_cast<std::size_t>(i)].first);
        if (i == 4) {
            require(world.remainingBirds() == 0, "5th shot must leave 0 queued birds.");
            require(world.phase() == PlumeSiege::MatchPhase::Playing,
                "Match must stay Playing while the last projectile is still flying.");
        }
        if (shots2[static_cast<std::size_t>(i)].second > 0) {
            stepWorld(world, shots2[static_cast<std::size_t>(i)].second);
            world.activateFlightAbility();
        }
        // На последнем выстреле ждём, пока завершится полёт и оценка конца хода.
        stepWorld(world, i == 4 ? 720 : 360);
        std::cout << "  L2 shot " << (i + 1) << ": targets=" << world.aliveTargets()
                  << " blocks=" << world.activeBlocks()
                  << " score=" << world.score() << " [";
        for (const auto& pos : world.aliveTargetPositions()) {
            std::cout << "(" << pos.x << "," << pos.y << ") ";
        }
        std::cout << "]\n";
    }
    stepWorld(world, 360);
    require(world.phase() == PlumeSiege::MatchPhase::Won, "Level 2 must be winnable within 5 units.");

    require(world.loadLevel(files, "plume_siege/level3.txt", err), "loadLevel 3 failed.");
    const std::array<std::pair<NeuexpEngine::Vector2, int>, 5> shots3{{
        {{92, -32}, 16},  // Swift низом в передний форпост (x=865)
        {{94, -36}, 18},  // Hammer в центральный ящик (x=965) -> подрыв центра
        {{82, -24}, 16},  // Swift по (869, 558)
        {{96, -24}, 18},  // Hammer низом в (1014, 558)
        {{96, -20}, 18},  // Hammer добивание цели (1014, 558)
    }};
    for (int i = 0; i < 5 && world.phase() == PlumeSiege::MatchPhase::Playing; ++i) {
        while (world.phase() == PlumeSiege::MatchPhase::Playing
               && (!world.currentBird() || world.currentBird()->state() != PlumeSiege::BirdState::Aiming)) {
            stepWorld(world, 30);
        }
        if (world.phase() != PlumeSiege::MatchPhase::Playing) {
            break;
        }
        world.launchWithOffset(shots3[static_cast<std::size_t>(i)].first);
        stepWorld(world, shots3[static_cast<std::size_t>(i)].second);
        world.activateFlightAbility();
        stepWorld(world, 320);
        std::cout << "  L3 shot " << (i + 1) << ": targets=" << world.aliveTargets()
                  << " blocks=" << world.activeBlocks()
                  << " score=" << world.score() << " [";
        for (const auto& pos : world.aliveTargetPositions()) {
            std::cout << "(" << pos.x << "," << pos.y << ") ";
        }
        std::cout << "]\n";
    }
    if (world.phase() != PlumeSiege::MatchPhase::Won) {
        std::cout << "L3 remaining phase=" << static_cast<int>(world.phase())
                  << " targets=" << world.aliveTargets() << '\n';
    }
    stepWorld(world, 320);
    require(world.phase() == PlumeSiege::MatchPhase::Won, "Level 3 must be winnable within 5 units.");

    world.reset();
    for (int i = 0; i < 5; ++i) {
        while (world.phase() == PlumeSiege::MatchPhase::Playing
               && (!world.currentBird() || world.currentBird()->state() != PlumeSiege::BirdState::Aiming)) {
            stepWorld(world, 30);
        }
        if (world.phase() != PlumeSiege::MatchPhase::Playing) {
            break;
        }
        world.launchWithOffset(NeuexpEngine::Vector2{-40, -100});
        stepWorld(world, 420);
    }
    stepWorld(world, 360);
    std::cout << "After 5 misses: phase=" << static_cast<int>(world.phase())
              << " remaining=" << world.remainingBirds() << '\n';
    require(world.phase() == PlumeSiege::MatchPhase::Lost, "Missing all 5 units must end in Lost phase.");

    if (failures == 0) {
        std::cout << "PLUME_SIEGE_CHECKS_OK\n";
        return 0;
    }
    std::cout << "PLUME_SIEGE_CHECKS_FAILED: " << failures << '\n';
    return 1;
}
