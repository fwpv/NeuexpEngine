#include "world.h"

#include "collision/query.h"
#include "collision/shape.h"
#include "core/geometry.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

namespace PlumeSiege
{
namespace
{
constexpr float GravityY = 820.0F;
constexpr float GroundHeight = 140.0F;
// Урон считается по приведённой скорости соударения (|v_rel| * mass factor),
// чтобы тяжёлые нижние опоры не разрушались от статического веса верхних этажей,
// а конструкция требовала точных попаданий, а не разваливалась от касания.
constexpr float ImpactDamageSpeedThreshold = 140.0F;
constexpr float ImpactDamageScale = 0.22F;
constexpr float BirdSettleSpeed = 28.0F;
constexpr float BirdSettleDelay = 1.1F;
constexpr float MaxFlightSeconds = 6.5F;
constexpr float EndEvaluateDelay = 1.2F;
constexpr float MaxEndEvaluateWait = 6.0F;

NeuexpEngine::Vector2 clampedPull(NeuexpEngine::Vector2 anchor, NeuexpEngine::Vector2 cursor, float maxPull)
{
    const NeuexpEngine::Vector2 delta = cursor - anchor;
    const float dist = NeuexpEngine::length(delta);
    if (dist <= maxPull || dist <= 0.001F) {
        return cursor;
    }
    return anchor + (delta / dist) * maxPull;
}

// Позиция снаряда при натяжении: ограничение по длине натяжения и по земле.
// Правило общее для захвата и перетаскивания, иначе нажатие ниже уровня земли
// ставит снаряд внутрь земли, и на первом шаге физика выталкивает его вверх.
NeuexpEngine::Vector2 pulledPosition(NeuexpEngine::Vector2 anchor, NeuexpEngine::Vector2 cursor,
    float maxPull, float groundY, float radius)
{
    NeuexpEngine::Vector2 point = clampedPull(anchor, cursor, maxPull);
    point.y = std::min(point.y, groundY - radius - 2.0F);
    return point;
}
}

bool BattleWorld::load(const NeuexpEngine::ResourceFiles& files, const Assets& source,
    NeuexpEngine::ResourceError& error, const std::string& levelPath)
{
    assets = source;
    return loadLevel(files, levelPath, error);
}

bool BattleWorld::loadLevel(const NeuexpEngine::ResourceFiles& files, const std::string& levelPath,
    NeuexpEngine::ResourceError& error)
{
    if (!level.load(files, levelPath, error)) {
        return false;
    }
    reset();
    return true;
}

void BattleWorld::reset()
{
    birdsById.clear();
    blocksById.clear();
    targetsById.clear();
    scene.clear();
    scene.physics().gravity = NeuexpEngine::Vector2{0, GravityY};
    queuedBirdIds.clear();
    trailPoints.clear();
    particles.clear();
    popups.clear();
    soundQueue.clear();

    activeBirdId = 0;
    pulling = false;
    pullPosition = level.slingshotAnchor;
    trailClock = 0;
    flightClock = 0;
    endEvaluateClock = 0;
    endMaxWaitClock = 0;
    graceClock = 0.8F;
    totalScore = 0;
    shakeTime = 0;
    shakeMagnitude = 0;
    matchPhase = MatchPhase::Playing;
    cameraPos = NeuexpEngine::Vector2{680, 385};
    cameraZoom = 1.0F;
    manualCamera = false;
    panning = false;

    buildScene();
    loadNextBird();
}

void BattleWorld::buildScene()
{
    // Земля и невидимые барьеры-сенсоры по периметру арены.
    {
        auto ground = std::make_unique<NeuexpEngine::GameObject>();
        ground->setName("ground");
        ground->setGroup("ground");
        ground->transform().position = NeuexpEngine::Vector2{WorldWidth * 0.5F, level.groundY + GroundHeight * 0.5F};
        NeuexpEngine::Collider col(NeuexpEngine::Box{NeuexpEngine::Vector2{},
            NeuexpEngine::Size2{WorldWidth + 800, GroundHeight}, 0});
        col.layer = GroundLayer;
        col.mask = NeuexpEngine::AllCollisionLayers;
        col.friction = 0.88F;
        col.restitution = 0.12F;
        ground->collider() = col;
        groundId = scene.add(std::move(ground));
    }

    auto makeSensor = [this](const char* name, NeuexpEngine::Vector2 pos, NeuexpEngine::Size2 size) {
        auto sensor = std::make_unique<NeuexpEngine::GameObject>();
        sensor->setName(name);
        sensor->setGroup("sensor");
        sensor->setVisible(false);
        sensor->transform().position = pos;
        NeuexpEngine::Collider col(NeuexpEngine::Box{NeuexpEngine::Vector2{}, size, 0});
        col.layer = SensorLayer;
        col.mask = BirdLayer | StructureLayer | TargetLayer;
        col.trigger = true;
        sensor->collider() = col;
        return scene.add(std::move(sensor));
    };
    outSensorLeftId = makeSensor("sensor-left", NeuexpEngine::Vector2{-260, 260}, NeuexpEngine::Size2{80, 1400});
    outSensorRightId = makeSensor("sensor-right", NeuexpEngine::Vector2{WorldWidth + 80, 260},
        NeuexpEngine::Size2{80, 1400});
    outSensorTopId = makeSensor("sensor-top", NeuexpEngine::Vector2{WorldWidth * 0.5F, -620},
        NeuexpEngine::Size2{WorldWidth + 900, 80});

    // Конструкция из блоков разных материалов.
    initialBlocks = 0;
    for (std::size_t index = 0; index < level.blocks.size(); ++index) {
        const BlockSpec& spec = level.blocks[index];
        const std::array<NeuexpEngine::Texture, 2>* textures = &assets.woodTextures;
        if (spec.material == BlockMaterial::Ice) {
            textures = &assets.iceTextures;
        } else if (spec.material == BlockMaterial::Stone) {
            textures = &assets.stoneTextures;
        } else if (spec.material == BlockMaterial::Crate) {
            textures = &assets.crateTextures;
        }
        auto block = std::make_unique<BlockObject>(spec.material, spec.size, *textures);
        block->setName("block-" + std::to_string(index));
        block->transform().position = spec.position;
        block->transform().rotation = NeuexpEngine::degreesToRadians(spec.angleDegrees);
        BlockObject* blockPtr = block.get();
        const NeuexpEngine::ObjectId blockId = scene.add(std::move(block));
        blocksById.emplace(blockId, blockPtr);
        ++initialBlocks;
    }

    // Цели (пауко-крабы).
    initialTargets = 0;
    for (std::size_t index = 0; index < level.targets.size(); ++index) {
        const TargetSpec& spec = level.targets[index];
        auto target = std::make_unique<TargetObject>(spec.radius, assets.targetBot);
        target->setName("target-" + std::to_string(index));
        target->transform().position = spec.position;
        TargetObject* targetPtr = target.get();
        const NeuexpEngine::ObjectId targetId = scene.add(std::move(target));
        targetsById.emplace(targetId, targetPtr);
        ++initialTargets;
    }

    // Очередь из 5 бойцов перед рогаткой.
    for (std::size_t index = 0; index < level.birds.size(); ++index) {
        const BirdKind kind = level.birds[index];
        const auto& anim = kind == BirdKind::Hammer ? assets.hammerBird : assets.swiftBird;
        auto bird = std::make_unique<BirdObject>(kind, anim);
        bird->transform().position = NeuexpEngine::Vector2{
            level.slingshotAnchor.x - 42.0F - static_cast<float>(index) * 34.0F,
            level.groundY - bird->radius()};
        // Пока боец ждёт своей очереди, физика выключена, а столкновения с прочими отключены.
        bird->collider().enabled = false;
        BirdObject* birdPtr = bird.get();
        const NeuexpEngine::ObjectId birdId = scene.add(std::move(bird));
        birdsById.emplace(birdId, birdPtr);
        queuedBirdIds.push_back(birdId);
    }
}

void BattleWorld::destroyEntity(NeuexpEngine::ObjectId id)
{
    birdsById.erase(id);
    blocksById.erase(id);
    targetsById.erase(id);
    scene.destroy(id);
}

BirdObject* BattleWorld::findBird(NeuexpEngine::ObjectId id)
{
    const auto found = birdsById.find(id);
    return found != birdsById.end() ? found->second : nullptr;
}

const BirdObject* BattleWorld::findBird(NeuexpEngine::ObjectId id) const
{
    const auto found = birdsById.find(id);
    return found != birdsById.end() ? found->second : nullptr;
}

BlockObject* BattleWorld::findBlock(NeuexpEngine::ObjectId id)
{
    const auto found = blocksById.find(id);
    return found != blocksById.end() ? found->second : nullptr;
}

TargetObject* BattleWorld::findTarget(NeuexpEngine::ObjectId id)
{
    const auto found = targetsById.find(id);
    return found != targetsById.end() ? found->second : nullptr;
}

void BattleWorld::loadNextBird()
{
    if (queuedBirdIds.empty()) {
        activeBirdId = 0;
        return;
    }
    activeBirdId = queuedBirdIds.front();
    queuedBirdIds.erase(queuedBirdIds.begin());
    if (BirdObject* bird = findBird(activeBirdId)) {
        bird->setFlightState(BirdState::Aiming);
        bird->disablePhysics();
        bird->collider().enabled = false;
        bird->setPose(level.slingshotAnchor, 0);
        pullPosition = level.slingshotAnchor;
    }
    // Подвинуть оставшуюся очередь ближе к рогатке.
    for (std::size_t index = 0; index < queuedBirdIds.size(); ++index) {
        if (BirdObject* waiting = findBird(queuedBirdIds[index])) {
            waiting->setPose(NeuexpEngine::Vector2{
                level.slingshotAnchor.x - 46.0F - static_cast<float>(index) * 34.0F,
                level.groundY - waiting->radius()}, 0);
        }
    }
}

bool BattleWorld::beginPull(NeuexpEngine::Vector2 worldPoint)
{
    if (matchPhase != MatchPhase::Playing) {
        return false;
    }
    BirdObject* bird = findBird(activeBirdId);
    if (!bird || bird->state() != BirdState::Aiming) {
        return false;
    }
    // Точная проверка попадания по спрайту (в т.ч. по непрозрачным пикселям через Sprite::hitTest)
    // и допуск в радиус захвата вокруг рогатки.
    const NeuexpEngine::Vector2 localPoint = worldPoint - bird->transform().position
        + bird->visual().transform.origin;
    const bool hitSprite = bird->visual().hitTest(localPoint, true, 0.2F);
    const bool nearAnchor = NeuexpEngine::distance(worldPoint, level.slingshotAnchor) <= 68.0F;
    if (!hitSprite && !nearAnchor) {
        return false;
    }
    pulling = true;
    pullPosition = pulledPosition(level.slingshotAnchor, worldPoint, MaxPullDistance, level.groundY,
        bird->radius());
    bird->transform().position = pullPosition;
    soundQueue.push_back(Sound::Stretch);
    return true;
}

void BattleWorld::updatePull(NeuexpEngine::Vector2 worldPoint)
{
    if (!pulling) {
        return;
    }
    BirdObject* bird = findBird(activeBirdId);
    if (!bird || bird->state() != BirdState::Aiming) {
        pulling = false;
        return;
    }
    pullPosition = pulledPosition(level.slingshotAnchor, worldPoint, MaxPullDistance, level.groundY,
        bird->radius());
    bird->transform().position = pullPosition;
    const NeuexpEngine::Vector2 aimDir = level.slingshotAnchor - pullPosition;
    if (NeuexpEngine::lengthSquared(aimDir) > 4.0F) {
        bird->transform().rotation = std::atan2(aimDir.y, aimDir.x);
    }
}

bool BattleWorld::releasePull()
{
    if (!pulling) {
        return false;
    }
    pulling = false;
    BirdObject* bird = findBird(activeBirdId);
    if (!bird || bird->state() != BirdState::Aiming) {
        return false;
    }
    const NeuexpEngine::Vector2 pullVector = level.slingshotAnchor - pullPosition;
    const float pullDist = NeuexpEngine::length(pullVector);
    if (pullDist < 16.0F) {
        bird->setPose(level.slingshotAnchor, 0);
        pullPosition = level.slingshotAnchor;
        return false;
    }

    launchWithOffset(pullVector);
    return true;
}

void BattleWorld::launchWithOffset(NeuexpEngine::Vector2 pullVector)
{
    BirdObject* bird = findBird(activeBirdId);
    if (!bird || bird->state() != BirdState::Aiming) {
        return;
    }
    const float pullDist = NeuexpEngine::length(pullVector);
    const float clampedDist = std::min(pullDist, MaxPullDistance);
    const NeuexpEngine::Vector2 dir = pullDist > 0.001F ? (pullVector / pullDist) : NeuexpEngine::Vector2{1, 0};

    NeuexpEngine::PhysicsBody bodySettings;
    bodySettings.type = NeuexpEngine::BodyType::Dynamic;
    bodySettings.density = bird->kind() == BirdKind::Hammer ? 2.4F : 1.55F;
    bodySettings.linearDamping = bird->kind() == BirdKind::Hammer ? 0.015F : 0.03F;
    bodySettings.angularDamping = 0.12F;
    const float speedScale = LaunchVelocityScale * (bird->kind() == BirdKind::Hammer ? 1.18F : 1.0F);
    bodySettings.velocity = dir * (clampedDist * speedScale);
    bird->collider().enabled = true;
    bird->enablePhysics(bodySettings);
    bird->setFlightState(BirdState::Flying);
    trailPoints.clear();
    trailClock = 0;
    flightClock = 0;
    endEvaluateClock = 0;
    endMaxWaitClock = 0;
    soundQueue.push_back(Sound::Launch);
}

void BattleWorld::beginPan(NeuexpEngine::Vector2 screenPoint)
{
    if (pulling) {
        return;
    }
    panning = true;
    manualCamera = true;
    panLastScreen = screenPoint;
}

void BattleWorld::updatePan(NeuexpEngine::Vector2 screenPoint)
{
    if (!panning) {
        return;
    }
    const NeuexpEngine::Vector2 deltaScreen = screenPoint - panLastScreen;
    panLastScreen = screenPoint;
    NeuexpEngine::Vector2 worldPrev;
    NeuexpEngine::Vector2 worldCurr;
    if (cameraView.screenToWorld(NeuexpEngine::Vector2{}, worldPrev)
        && cameraView.screenToWorld(deltaScreen, worldCurr)) {
        cameraPos -= (worldCurr - worldPrev);
    } else {
        cameraPos -= deltaScreen / std::max(0.25F, cameraZoom);
    }
    cameraPos.x = std::clamp(cameraPos.x, 220.0F, 1260.0F);
    cameraPos.y = std::clamp(cameraPos.y, 180.0F, 480.0F);
}

void BattleWorld::endPan()
{
    panning = false;
}

void BattleWorld::resetCameraToAuto()
{
    panning = false;
    manualCamera = false;
}

bool BattleWorld::activateFlightAbility()
{
    if (matchPhase != MatchPhase::Playing) {
        return false;
    }
    BirdObject* bird = findBird(activeBirdId);
    if (!bird || !bird->abilityAvailable()) {
        return false;
    }
    bird->triggerAbility();
    if (bird->kind() == BirdKind::Swift) {
        soundQueue.push_back(Sound::AbilityDash);
        spawnBlastEffects(bird->transform().position, NeuexpEngine::Color{1.0F, 0.55F, 0.30F, 1.0F});
    } else {
        soundQueue.push_back(Sound::AbilitySlam);
        spawnBlastEffects(bird->transform().position, NeuexpEngine::Color{0.35F, 0.68F, 1.0F, 1.0F});
    }
    return true;
}

void BattleWorld::adjustZoom(float delta)
{
    cameraZoom = std::clamp(cameraZoom + delta, 0.72F, 1.45F);
}

void BattleWorld::update(float deltaTime)
{
    soundQueue.clear();
    if (graceClock > 0) {
        graceClock = std::max(0.0F, graceClock - deltaTime);
    }
    if (shakeTime > 0) {
        shakeTime = std::max(0.0F, shakeTime - deltaTime);
    }

    scene.update(deltaTime);
    processContacts();
    updateActiveFlight(deltaTime);
    updateParticles(deltaTime);
    updateCamera(deltaTime);
    evaluateMatchPhase(deltaTime);
}

void BattleWorld::processContacts()
{
    const auto& events = scene.physics().contactEvents();
    struct PendingBlast
    {
        NeuexpEngine::Vector2 center;
    };
    std::vector<PendingBlast> blasts;

    // Защита на время первого кадра, но сама конструкция абсолютно устойчива и не рушится без выстрела.
    auto handleHit = [&](NeuexpEngine::ObjectId id, NeuexpEngine::ObjectId otherId, float normalImpulse,
                           const NeuexpEngine::PhysicsContact& contact) {
        if (graceClock > 0) {
            return;
        }
        const NeuexpEngine::GameObject* selfObj = scene.find(id);
        const NeuexpEngine::GameObject* otherObj = scene.find(otherId);
        if (!selfObj || !otherObj) {
            return;
        }
        const NeuexpEngine::Vector2 relVel = selfObj->body().velocity - otherObj->body().velocity;
        const float relSpeed = NeuexpEngine::length(relVel);
        if (relSpeed < ImpactDamageSpeedThreshold) {
            return;
        }
        const float otherMass = otherObj->body().type == NeuexpEngine::BodyType::Dynamic
            ? std::clamp(otherObj->body().mass / 1500.0F, 0.5F, 3.5F)
            : 1.35F;
        const float effectiveImpact = (relSpeed - ImpactDamageSpeedThreshold) * otherMass
            + std::max(0.0F, normalImpulse - 19000.0F) * 0.0009F;

        if (BlockObject* block = findBlock(id)) {
            // Раскрученный бронежук наносит повышенный таранный урон.
            float spinBonus = 0.0F;
            if (const BirdObject* bird = findBird(otherId)) {
                if (bird->isSpinActive()) {
                    spinBonus = 65.0F;
                }
            }
            const float damage = effectiveImpact * ImpactDamageScale + spinBonus;
            if (damage < 6.0F) {
                return;
            }
            if (block->applyDamage(damage)) {
                const NeuexpEngine::Vector2 pos = block->transform().position;
                const int pts = block->scoreValue();
                totalScore += pts;
                spawnDebris(pos, block->debrisColor(), 8);
                spawnScorePopup(pos, pts, NeuexpEngine::Color{1.0F, 0.92F, 0.45F, 1.0F});
                if (block->material() == BlockMaterial::Crate) {
                    blasts.push_back(PendingBlast{pos});
                } else if (block->material() == BlockMaterial::Ice) {
                    soundQueue.push_back(Sound::HitIce);
                } else if (block->material() == BlockMaterial::Stone) {
                    soundQueue.push_back(Sound::HitStone);
                } else {
                    soundQueue.push_back(Sound::HitWood);
                }
                destroyEntity(id);
            } else if (damage > 18.0F) {
                if (block->material() == BlockMaterial::Ice) {
                    soundQueue.push_back(Sound::HitIce);
                } else if (block->material() == BlockMaterial::Stone) {
                    soundQueue.push_back(Sound::HitStone);
                } else {
                    soundQueue.push_back(Sound::HitWood);
                }
                if (contact.pointCount > 0) {
                    spawnDebris(contact.points[0], block->debrisColor(), 3);
                }
            }
            return;
        }
    // Порог чувствительности целей к прямому удару и падающим обломкам.
    if (TargetObject* target = findTarget(id)) {
        const float damage = effectiveImpact * (ImpactDamageScale * 1.45F);
            if (damage < 6.0F) {
                return;
            }
            if (target->applyDamage(damage)) {
                const NeuexpEngine::Vector2 pos = target->transform().position;
                totalScore += 500;
                soundQueue.push_back(Sound::TargetDown);
                spawnDebris(pos, NeuexpEngine::Color{0.58F, 0.84F, 0.38F, 1.0F}, 10);
                spawnScorePopup(pos, 500, NeuexpEngine::Color{0.48F, 1.0F, 0.58F, 1.0F});
                destroyEntity(id);
            }
        }
    };

    for (const NeuexpEngine::PhysicsContactEvent& event : events) {
        const auto& c = event.contact;
        // Триггер-сенсоры по краям арены удаляют вылетевшие обломки и завершают полёт.
        if (c.sensor) {
            if (event.phase == NeuexpEngine::ContactPhase::Begin) {
                const bool firstIsSensor = c.first == outSensorLeftId || c.first == outSensorRightId
                    || c.first == outSensorTopId;
                const NeuexpEngine::ObjectId otherId = firstIsSensor ? c.second : c.first;
                if (otherId == activeBirdId) {
                    if (BirdObject* bird = findBird(activeBirdId)) {
                        bird->setFlightState(BirdState::Settled);
                        flightClock = 0;
                    }
                }
                if (otherId != groundId) {
                    if (TargetObject* target = findTarget(otherId)) {
                        totalScore += 500;
                        soundQueue.push_back(Sound::TargetDown);
                        spawnScorePopup(target->transform().position, 500,
                            NeuexpEngine::Color{0.48F, 1.0F, 0.58F, 1.0F});
                    }
                    destroyEntity(otherId);
                }
            }
            continue;
        }

        if (event.phase != NeuexpEngine::ContactPhase::Begin) {
            continue;
        }

        const float impulse = std::fabs(c.normalImpulse) + 0.35F * std::fabs(c.tangentImpulse);
        const auto handleActiveImpact = [&](NeuexpEngine::ObjectId birdId, NeuexpEngine::ObjectId hitId) {
            BirdObject* bird = findBird(birdId);
            if (!bird) {
                return;
            }
            bird->markImpacted();
            if (bird->isSpinActive() && hitId != groundId) {
                // Раскрутка по часовой стрелке даёт бронежуку рывок вперёд вдоль поверхности.
                bird->applyImpulse(NeuexpEngine::Vector2{240000.0F, -90000.0F});
                shakeTime = 0.22F;
                shakeMagnitude = 7.0F;
            }
        };
        if (c.first == activeBirdId) {
            handleActiveImpact(c.first, c.second);
        }
        if (c.second == activeBirdId) {
            handleActiveImpact(c.second, c.first);
        }

        handleHit(c.first, c.second, impulse, c);
        handleHit(c.second, c.first, impulse, c);
    }

    for (const PendingBlast& blast : blasts) {
        triggerBlast(blast.center, 110.0F, 64000.0F);
    }
}

void BattleWorld::triggerBlast(NeuexpEngine::Vector2 center, float radius, float impulseStrength)
{
    soundQueue.push_back(Sound::Blast);
    shakeTime = 0.34F;
    shakeMagnitude = 12.0F;
    spawnBlastEffects(center, NeuexpEngine::Color{1.0F, 0.56F, 0.18F, 1.0F});

    const NeuexpEngine::Circle blastShape(center, radius);
    for (NeuexpEngine::GameObject* object : scene.findAll()) {
        if (!object->collider().enabled || object->body().type != NeuexpEngine::BodyType::Dynamic) {
            continue;
        }
        const NeuexpEngine::CollisionShape worldShape = object->collider().worldShape(object->transform());
        if (!NeuexpEngine::overlaps(blastShape, worldShape)) {
            continue;
        }
        const NeuexpEngine::Vector2 delta = object->transform().position - center;
        const float distance = std::max(18.0F, NeuexpEngine::length(delta));
        const float falloff = std::clamp(1.0F - distance / radius, 0.12F, 1.0F);
        const NeuexpEngine::Vector2 direction = delta / distance;
        object->applyImpulseAtPoint(direction * (impulseStrength * falloff), object->transform().position);

        if (BlockObject* block = findBlock(object->id())) {
            if (block->applyDamage(48.0F * falloff)) {
                totalScore += block->scoreValue();
                spawnDebris(block->transform().position, block->debrisColor(), 6);
                spawnScorePopup(block->transform().position, block->scoreValue(),
                    NeuexpEngine::Color{1.0F, 0.86F, 0.35F, 1.0F});
                destroyEntity(block->id());
            }
        } else if (TargetObject* target = findTarget(object->id())) {
            if (target->applyDamage(45.0F * falloff)) {
                totalScore += 500;
                soundQueue.push_back(Sound::TargetDown);
                spawnDebris(target->transform().position, NeuexpEngine::Color{0.58F, 0.84F, 0.38F, 1.0F}, 8);
                spawnScorePopup(target->transform().position, 500,
                    NeuexpEngine::Color{0.48F, 1.0F, 0.58F, 1.0F});
                destroyEntity(target->id());
            }
        }
    }
}

void BattleWorld::spawnDebris(NeuexpEngine::Vector2 position, NeuexpEngine::Color color, int count)
{
    std::uniform_real_distribution<float> angleDist(0.0F, 2.0F * NeuexpEngine::Pi);
    std::uniform_real_distribution<float> speedDist(90.0F, 280.0F);
    std::uniform_real_distribution<float> spinDist(-9.0F, 9.0F);
    for (int index = 0; index < count; ++index) {
        Particle particle;
        particle.sprite = (index % 3 == 0) ? assets.smokeParticle : assets.shardParticle;
        particle.sprite.size = NeuexpEngine::Size2{18, 18};
        particle.sprite.transform.origin = NeuexpEngine::Vector2{9, 9};
        particle.position = position;
        const float angle = angleDist(rng);
        const float speed = speedDist(rng);
        particle.velocity = NeuexpEngine::Vector2{std::cos(angle) * speed, std::sin(angle) * speed - 90.0F};
        particle.angle = angle;
        particle.angularVelocity = spinDist(rng);
        particle.scaleStart = 1.0F;
        particle.scaleEnd = 0.25F;
        particle.lifetime = 0.55F;
        particle.tint = color;
        particles.push_back(particle);
    }
}

void BattleWorld::spawnBlastEffects(NeuexpEngine::Vector2 position, NeuexpEngine::Color color)
{
    Particle ring;
    ring.sprite = assets.ringParticle;
    ring.sprite.size = NeuexpEngine::Size2{32, 32};
    ring.sprite.transform.origin = NeuexpEngine::Vector2{16, 16};
    ring.position = position;
    ring.scaleStart = 0.8F;
    ring.scaleEnd = 5.0F;
    ring.lifetime = 0.32F;
    ring.tint = color;
    particles.push_back(ring);

    std::uniform_real_distribution<float> angleDist(0.0F, 2.0F * NeuexpEngine::Pi);
    std::uniform_real_distribution<float> speedDist(140.0F, 360.0F);
    for (int i = 0; i < 12; ++i) {
        Particle spark;
        spark.sprite = (i % 2 == 0) ? assets.sparkParticle : assets.smokeParticle;
        spark.sprite.size = NeuexpEngine::Size2{22, 22};
        spark.sprite.transform.origin = NeuexpEngine::Vector2{11, 11};
        spark.position = position;
        const float angle = angleDist(rng);
        const float speed = speedDist(rng);
        spark.velocity = NeuexpEngine::Vector2{std::cos(angle) * speed, std::sin(angle) * speed};
        spark.scaleStart = 1.1F;
        spark.scaleEnd = 0.1F;
        spark.lifetime = 0.42F;
        spark.tint = color;
        particles.push_back(spark);
    }
}

void BattleWorld::spawnScorePopup(NeuexpEngine::Vector2 position, int value, NeuexpEngine::Color color)
{
    ScorePopup popup;
    popup.text = "+" + std::to_string(value);
    popup.position = position + NeuexpEngine::Vector2{0, -18};
    popup.color = color;
    popups.push_back(std::move(popup));
}

void BattleWorld::updateActiveFlight(float deltaTime)
{
    BirdObject* bird = findBird(activeBirdId);
    if (!bird) {
        if (matchPhase == MatchPhase::Playing && !queuedBirdIds.empty()) {
            loadNextBird();
        }
        return;
    }
    if (bird->state() != BirdState::Flying) {
        if (bird->state() == BirdState::Settled && matchPhase == MatchPhase::Playing && !queuedBirdIds.empty()) {
            loadNextBird();
        }
        return;
    }

    trailClock += deltaTime;
    if (trailClock >= 0.04F) {
        trailClock = 0;
        if (trailPoints.size() < 48) {
            trailPoints.push_back(bird->transform().position);
        }
    }

    const float speed = NeuexpEngine::length(bird->body().velocity);
    if (speed < BirdSettleSpeed || bird->body().sleeping) {
        bird->addSettleTime(deltaTime);
    } else {
        bird->resetSettleTimer();
    }
    flightClock += deltaTime;

    if (bird->settleTimer() >= BirdSettleDelay || flightClock >= MaxFlightSeconds) {
        bird->setFlightState(BirdState::Settled);
        flightClock = 0;
        if (matchPhase == MatchPhase::Playing && !queuedBirdIds.empty()) {
            loadNextBird();
        }
    }
}

void BattleWorld::updateParticles(float deltaTime)
{
    for (Particle& particle : particles) {
        particle.age += deltaTime;
        particle.velocity.y += 280.0F * deltaTime;
        particle.position += particle.velocity * deltaTime;
        particle.angle += particle.angularVelocity * deltaTime;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& p) { return p.age >= p.lifetime; }), particles.end());

    for (ScorePopup& popup : popups) {
        popup.age += deltaTime;
        popup.position.y -= 38.0F * deltaTime;
    }
    popups.erase(std::remove_if(popups.begin(), popups.end(),
        [](const ScorePopup& popup) { return popup.age >= popup.lifetime; }), popups.end());
}

void BattleWorld::updateCamera(float deltaTime)
{
    if (manualCamera || pulling) {
        return;
    }
    NeuexpEngine::Vector2 desired{680, 385};
    const BirdObject* bird = findBird(activeBirdId);
    if (bird && bird->state() == BirdState::Flying) {
        desired.x = std::clamp(bird->transform().position.x + 140.0F, 480.0F, 1020.0F);
        desired.y = std::clamp(bird->transform().position.y + 30.0F, 260.0F, 415.0F);
    } else {
        desired = NeuexpEngine::Vector2{735, 385};
    }
    const float blend = 1.0F - std::exp(-5.5F * deltaTime);
    cameraPos += (desired - cameraPos) * blend;
}

void BattleWorld::evaluateMatchPhase(float deltaTime)
{
    if (matchPhase != MatchPhase::Playing) {
        return;
    }
    // Уровень завершается победой сразу только если разрушена вся геометрия И уничтожены все пауки.
    if (aliveTargets() == 0 && activeBlocks() == 0) {
        matchPhase = MatchPhase::Won;
        const int unusedBonus = remainingBirds() * 1000;
        totalScore += unusedBonus;
        if (unusedBonus > 0) {
            spawnScorePopup(level.slingshotAnchor + NeuexpEngine::Vector2{0, -60}, unusedBonus,
                NeuexpEngine::Color{0.55F, 0.92F, 1.0F, 1.0F});
        }
        soundQueue.push_back(Sound::Victory);
        return;
    }

    const BirdObject* bird = findBird(activeBirdId);
    const bool noActiveFlight = !bird || bird->state() == BirdState::Settled;
    if (queuedBirdIds.empty() && noActiveFlight) {
        // Когда закончились все бойцы, ждём полной остановки всех объектов и эффектов хода.
        bool anyMoving = !particles.empty();
        if (!anyMoving) {
            for (const NeuexpEngine::GameObject* object : scene.findAll()) {
                if (object->body().type == NeuexpEngine::BodyType::Dynamic && !object->body().sleeping) {
                    if (NeuexpEngine::lengthSquared(object->body().velocity) > 25.0F
                        || std::fabs(object->body().angularVelocity) > 0.15F) {
                        anyMoving = true;
                        break;
                    }
                }
            }
        }
        if (!anyMoving) {
            endEvaluateClock += deltaTime;
        } else {
            endEvaluateClock = 0;
        }
        endMaxWaitClock += deltaTime;
        if (endEvaluateClock >= EndEvaluateDelay || endMaxWaitClock >= MaxEndEvaluateWait) {
            if (aliveTargets() == 0) {
                matchPhase = MatchPhase::Won;
                soundQueue.push_back(Sound::Victory);
            } else {
                matchPhase = MatchPhase::Lost;
                soundQueue.push_back(Sound::Defeat);
            }
        }
    }
}

bool BattleWorld::prepareView(int width, int height, NeuexpEngine::CameraError& error)
{
    NeuexpEngine::Camera2& cam = scene.camera();
    cam.referenceSize = NeuexpEngine::Size2{1280, 720};
    cam.mode = NeuexpEngine::ViewportMode::Expand;
    cam.zoom = cameraZoom;
    NeuexpEngine::Vector2 shakeOffset;
    if (shakeTime > 0) {
        const float factor = shakeMagnitude * (shakeTime / 0.34F);
        shakeOffset = NeuexpEngine::Vector2{std::sin(shakeTime * 65.0F) * factor,
            std::cos(shakeTime * 52.0F) * factor * 0.7F};
    }
    cam.position = cameraPos + shakeOffset;
    return scene.createView(width, height, cameraView, error);
}

void BattleWorld::draw(NeuexpEngine::Renderer2D& renderer, const Assets& source) const
{
    renderer.setWorldView(cameraView);
    drawBackground(renderer, source);
    drawLauncherBack(renderer, source);
    drawAimTrajectory(renderer);
    scene.draw(renderer);
    drawLauncherFront(renderer, source);
    drawParticlesAndPopups(renderer);
    if (showDebugPhysics) {
        drawPhysicsOverlay(renderer);
    }
}

void BattleWorld::drawBackground(NeuexpEngine::Renderer2D& renderer, const Assets& source) const
{
    const NeuexpEngine::Rect visible = cameraView.worldBounds;
    NeuexpEngine::DrawOptions skyOptions;
    skyOptions.layer = -20;
    renderer.drawTexture(source.sky, visible, skyOptions);

    // Облака (слой -16).
    for (int i = -1; i <= 4; ++i) {
        NeuexpEngine::Sprite cloud = source.clouds[static_cast<std::size_t>(std::abs(i) % 2)];
        cloud.size = NeuexpEngine::Size2{190, 95};
        cloud.transform.position = NeuexpEngine::Vector2{
            static_cast<float>(i) * 380.0F + visible.position.x * 0.65F,
            75.0F + static_cast<float>((std::abs(i) * 37) % 90)};
        NeuexpEngine::DrawOptions opt;
        opt.layer = -16;
        renderer.drawSprite(cloud, opt);
    }

    // Холмы и дальние горы с параллаксом (слой -12, бесшовная полоса через Repeat по X).
    const float hillWidth = 512.0F;
    const float hillOffset = visible.position.x * 0.45F;
    const float spanWidth = visible.size.width + hillWidth * 2.0F;
    const float phase = std::fmod(visible.position.x - hillOffset, hillWidth);
    const float positivePhase = phase < 0 ? phase + hillWidth : phase;
    const float spanLeft = visible.position.x - positivePhase - hillWidth;
    NeuexpEngine::TextureSampling hillSampling;
    hillSampling.filter = NeuexpEngine::TextureFilter::Linear;
    hillSampling.wrapX = NeuexpEngine::TextureWrap::Repeat;
    hillSampling.wrapY = NeuexpEngine::TextureWrap::Clamp;
    hillSampling.repeats = NeuexpEngine::Vector2{spanWidth / hillWidth, 1.0F};
    NeuexpEngine::DrawOptions hillOpt;
    hillOpt.layer = -12;
    renderer.drawTexture(source.hills,
        NeuexpEngine::Rect{spanLeft, level.groundY - 156.0F, spanWidth, 160.0F},
        hillOpt, hillSampling);

    // Почва с повторением текстуры, привязанной к мировым координатам x (слой -5).
    const float tileWorldSize = 64.0F;
    const float groundMod = std::fmod(visible.position.x, tileWorldSize);
    const float positiveGroundMod = groundMod < 0 ? groundMod + tileWorldSize : groundMod;
    const float groundLeft = visible.position.x - positiveGroundMod - tileWorldSize;
    const float groundDrawWidth = visible.size.width + tileWorldSize * 2.0F;
    const float groundDrawHeight = std::max(140.0F, visible.position.y + visible.size.height - level.groundY + 40.0F);
    NeuexpEngine::TextureSampling groundSampling;
    groundSampling.wrapX = NeuexpEngine::TextureWrap::Repeat;
    groundSampling.wrapY = NeuexpEngine::TextureWrap::Repeat;
    groundSampling.repeats = NeuexpEngine::Vector2{groundDrawWidth / tileWorldSize, groundDrawHeight / tileWorldSize};
    NeuexpEngine::DrawOptions groundOpt;
    groundOpt.layer = -5;
    renderer.drawTexture(source.ground,
        NeuexpEngine::Rect{groundLeft, level.groundY, groundDrawWidth, groundDrawHeight},
        groundOpt, groundSampling);
}

void BattleWorld::drawLauncherBack(NeuexpEngine::Renderer2D& renderer, const Assets& source) const
{
    NeuexpEngine::Sprite back = source.launcherBack;
    back.size = NeuexpEngine::Size2{56, 112};
    back.transform.position = NeuexpEngine::Vector2{level.slingshotAnchor.x - 24.0F, level.groundY - 110.0F};
    NeuexpEngine::DrawOptions opt;
    opt.layer = 0;
    renderer.drawSprite(back, opt);

    // Резинка задней ветки при натяжении.
    if (pulling) {
        NeuexpEngine::DrawOptions band;
        band.color = NeuexpEngine::Color{0.26F, 0.14F, 0.08F, 1.0F};
        band.lineWidth = 6.0F;
        band.layer = 0;
        renderer.drawLine(level.slingshotAnchor + NeuexpEngine::Vector2{14, -4}, pullPosition, band);
    }
}

void BattleWorld::drawLauncherFront(NeuexpEngine::Renderer2D& renderer, const Assets& source) const
{
    if (pulling) {
        NeuexpEngine::DrawOptions band;
        band.color = NeuexpEngine::Color{0.34F, 0.18F, 0.10F, 1.0F};
        band.lineWidth = 6.0F;
        band.layer = 4;
        renderer.drawLine(level.slingshotAnchor + NeuexpEngine::Vector2{-10, -2}, pullPosition, band);
    }
    NeuexpEngine::Sprite front = source.launcherFront;
    front.size = NeuexpEngine::Size2{56, 112};
    front.transform.position = NeuexpEngine::Vector2{level.slingshotAnchor.x - 28.0F, level.groundY - 110.0F};
    NeuexpEngine::DrawOptions opt;
    opt.layer = 5;
    renderer.drawSprite(front, opt);
}

void BattleWorld::drawAimTrajectory(NeuexpEngine::Renderer2D& renderer) const
{
    // След уже пролетевшей траектории.
    for (std::size_t i = 0; i < trailPoints.size(); ++i) {
        NeuexpEngine::DrawOptions dotOpt;
        dotOpt.color = NeuexpEngine::Color{1.0F, 0.96F, 0.85F, 0.65F};
        dotOpt.layer = 0;
        renderer.drawCircle(NeuexpEngine::Circle{trailPoints[i], (i % 2 == 0) ? 4.2F : 2.8F}, dotOpt);
    }

    if (!pulling || !showTrajectory) {
        return;
    }

    const NeuexpEngine::Vector2 pullVector = level.slingshotAnchor - pullPosition;
    const float pullDist = NeuexpEngine::length(pullVector);
    if (pullDist < 16.0F) {
        return;
    }
    const auto* bird = currentBird();
    const float speedScale = LaunchVelocityScale
        * (bird && bird->kind() == BirdKind::Hammer ? 1.18F : 1.0F);
    const NeuexpEngine::Vector2 v0 = pullVector * speedScale;
    const float stepDt = 0.065F;
    for (int step = 1; step <= 26; ++step) {
        const float t = static_cast<float>(step) * stepDt;
        const NeuexpEngine::Vector2 pt{
            pullPosition.x + v0.x * t,
            pullPosition.y + v0.y * t + 0.5F * GravityY * t * t};
        if (pt.y > level.groundY) {
            break;
        }
        // Точка прогноза подсвечивается красным, если пересекает блок конструкции.
        bool hitsStructure = false;
        for (const NeuexpEngine::GameObject* obj : scene.findByGroup("block")) {
            const auto shape = obj->collider().worldShape(obj->transform());
            if (NeuexpEngine::contains(shape, pt)) {
                hitsStructure = true;
                break;
            }
        }
        NeuexpEngine::DrawOptions dotOpt;
        dotOpt.layer = 6;
        dotOpt.color = hitsStructure
            ? NeuexpEngine::Color{1.0F, 0.35F, 0.25F, 0.95F}
            : NeuexpEngine::Color{1.0F, 0.95F, 0.55F, std::max(0.28F, 0.92F - static_cast<float>(step) * 0.025F)};
        renderer.drawCircle(NeuexpEngine::Circle{pt, hitsStructure ? 5.8F : 4.2F}, dotOpt);
        if (hitsStructure) {
            break;
        }
    }
}

void BattleWorld::drawParticlesAndPopups(NeuexpEngine::Renderer2D& renderer) const
{
    for (const Particle& particle : particles) {
        const float progress = std::clamp(particle.age / particle.lifetime, 0.0F, 1.0F);
        const float scale = particle.scaleStart + (particle.scaleEnd - particle.scaleStart) * progress;
        NeuexpEngine::Sprite sprite = particle.sprite;
        sprite.color = NeuexpEngine::Color{particle.tint.red, particle.tint.green,
            particle.tint.blue, 1.0F - progress};
        NeuexpEngine::DrawOptions opt;
        opt.layer = 7;
        opt.transform = NeuexpEngine::Transform2{particle.position, particle.angle,
            NeuexpEngine::Vector2{scale, scale}, NeuexpEngine::Vector2{}}.toAffine();
        renderer.drawSprite(sprite, opt);
    }

    for (const ScorePopup& popup : popups) {
        const float alpha = 1.0F - std::clamp(popup.age / popup.lifetime, 0.0F, 1.0F);
        NeuexpEngine::DrawOptions opt;
        opt.layer = 8;
        opt.color = NeuexpEngine::Color{popup.color.red, popup.color.green, popup.color.blue, alpha};
        // Пиксель отладочного шрифта масштабируется в целое число экранных пикселей с учётом зума камеры.
        const float worldPixel = std::max(1.0F, std::round(2.0F * cameraZoom)) / std::max(0.25F, cameraZoom);
        renderer.drawDebugText(popup.text, popup.position, opt, worldPixel, NeuexpEngine::TextAlignment::Center);
    }
}

void BattleWorld::drawPhysicsOverlay(NeuexpEngine::Renderer2D& renderer) const
{
    for (const NeuexpEngine::GameObject* object : scene.findAll()) {
        if (!object->collider().enabled) {
            continue;
        }
        const NeuexpEngine::CollisionShape shape = object->collider().worldShape(object->transform());
        NeuexpEngine::DrawOptions outline;
        outline.layer = 10;
        outline.lineWidth = 2.0F;
        if (object->collider().trigger) {
            outline.color = NeuexpEngine::Color{0.75F, 0.45F, 1.0F, 0.85F};
        } else if (object->body().type == NeuexpEngine::BodyType::Static) {
            outline.color = NeuexpEngine::Color{0.45F, 0.85F, 0.55F, 0.85F};
        } else if (object->body().sleeping) {
            outline.color = NeuexpEngine::Color{0.55F, 0.72F, 0.95F, 0.85F};
        } else {
            outline.color = NeuexpEngine::Color{1.0F, 0.82F, 0.25F, 0.95F};
        }
        if (shape.kind() == NeuexpEngine::CollisionShape::Kind::Circle) {
            renderer.drawCircle(shape.circle(), outline, NeuexpEngine::ShapeFill::Outline);
        } else if (shape.kind() == NeuexpEngine::CollisionShape::Kind::Rect) {
            renderer.drawRectangle(shape.rect(), outline, NeuexpEngine::ShapeFill::Outline);
        } else {
            renderer.drawPolygon(shape.box().corners(), outline, NeuexpEngine::ShapeFill::Outline);
        }
    }
}

int BattleWorld::remainingBirds() const
{
    int count = static_cast<int>(queuedBirdIds.size());
    if (const BirdObject* bird = findBird(activeBirdId)) {
        if (bird->state() == BirdState::Aiming || bird->state() == BirdState::Queued) {
            ++count;
        }
    }
    return count;
}

int BattleWorld::aliveTargets() const
{
    return static_cast<int>(scene.findByGroup("target").size());
}

int BattleWorld::activeBlocks() const
{
    return static_cast<int>(scene.findByGroup("block").size());
}

std::vector<NeuexpEngine::Vector2> BattleWorld::aliveTargetPositions() const
{
    std::vector<NeuexpEngine::Vector2> positions;
    for (const NeuexpEngine::GameObject* obj : scene.findByGroup("target")) {
        positions.push_back(obj->transform().position);
    }
    return positions;
}

float BattleWorld::destructionPercent() const
{
    if (initialBlocks <= 0) {
        return 0;
    }
    const int broken = std::max(0, initialBlocks - activeBlocks());
    return 100.0F * static_cast<float>(broken) / static_cast<float>(initialBlocks);
}

const BirdObject* BattleWorld::currentBird() const
{
    return findBird(activeBirdId);
}
}
