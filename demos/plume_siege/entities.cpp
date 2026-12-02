#include "entities.h"

#include "graphics/renderer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <utility>

namespace PlumeSiege
{
namespace
{
struct MaterialTraits
{
    float density = 1.0F;
    float friction = 0.7F;
    float restitution = 0.08F;
    float hp = 100.0F;
    int score = 100;
    NeuexpEngine::Color debris{0.76F, 0.54F, 0.30F, 1.0F};
};

MaterialTraits traitsOf(BlockMaterial material)
{
    switch (material) {
        case BlockMaterial::Ice:
            return {0.75F, 0.22F, 0.12F, 64.0F, 120, {0.65F, 0.90F, 1.0F, 1.0F}};
        case BlockMaterial::Wood:
            return {1.05F, 0.72F, 0.08F, 120.0F, 150, {0.78F, 0.54F, 0.28F, 1.0F}};
        case BlockMaterial::Stone:
            return {2.10F, 0.85F, 0.04F, 245.0F, 220, {0.58F, 0.61F, 0.66F, 1.0F}};
        case BlockMaterial::Crate:
            return {0.95F, 0.75F, 0.08F, 36.0F, 250, {0.95F, 0.55F, 0.20F, 1.0F}};
    }
    return {};
}

std::string trimLine(const std::string& line)
{
    const std::size_t comment = line.find('#');
    const std::string clean = comment == std::string::npos ? line : line.substr(0, comment);
    std::size_t start = 0;
    while (start < clean.size() && std::isspace(static_cast<unsigned char>(clean[start]))) {
        ++start;
    }
    std::size_t end = clean.size();
    while (end > start && std::isspace(static_cast<unsigned char>(clean[end - 1]))) {
        --end;
    }
    return clean.substr(start, end - start);
}
}

bool LevelSpec::load(const NeuexpEngine::ResourceFiles& files, const std::string& path,
    NeuexpEngine::ResourceError& error)
{
    std::string text;
    if (!files.readText(path, text, error)) {
        return false;
    }
    LevelSpec parsed;
    std::istringstream stream(text);
    std::string line;
    int lineNumber = 0;
    while (std::getline(stream, line)) {
        ++lineNumber;
        const std::string clean = trimLine(line);
        if (clean.empty()) {
            continue;
        }
        std::istringstream row(clean);
        std::string keyword;
        row >> keyword;
        if (keyword == "slingshot") {
            if (!(row >> parsed.slingshotAnchor.x >> parsed.slingshotAnchor.y)) {
                error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                    "Invalid slingshot entry at line " + std::to_string(lineNumber)};
                return false;
            }
        } else if (keyword == "ground_y") {
            if (!(row >> parsed.groundY)) {
                error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                    "Invalid ground_y entry at line " + std::to_string(lineNumber)};
                return false;
            }
        } else if (keyword == "birds") {
            std::string token;
            while (row >> token) {
                if (token == "swift") {
                    parsed.birds.push_back(BirdKind::Swift);
                } else if (token == "hammer") {
                    parsed.birds.push_back(BirdKind::Hammer);
                } else {
                    error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                        "Unknown bird kind '" + token + "' at line " + std::to_string(lineNumber)};
                    return false;
                }
            }
        } else if (keyword == "block") {
            std::string matName;
            BlockSpec block;
            if (!(row >> matName >> block.position.x >> block.position.y
                    >> block.size.width >> block.size.height >> block.angleDegrees)) {
                error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                    "Invalid block entry at line " + std::to_string(lineNumber)};
                return false;
            }
            if (matName == "wood") {
                block.material = BlockMaterial::Wood;
            } else if (matName == "ice") {
                block.material = BlockMaterial::Ice;
            } else if (matName == "stone") {
                block.material = BlockMaterial::Stone;
            } else if (matName == "crate") {
                block.material = BlockMaterial::Crate;
            } else {
                error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                    "Unknown block material '" + matName + "' at line " + std::to_string(lineNumber)};
                return false;
            }
            parsed.blocks.push_back(block);
        } else if (keyword == "target") {
            TargetSpec target;
            if (!(row >> target.position.x >> target.position.y >> target.radius)) {
                error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                    "Invalid target entry at line " + std::to_string(lineNumber)};
                return false;
            }
            parsed.targets.push_back(target);
        } else {
            error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
                "Unknown keyword '" + keyword + "' at line " + std::to_string(lineNumber)};
            return false;
        }
    }
    if (parsed.birds.empty() || parsed.blocks.empty() || parsed.targets.empty()) {
        error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
            "Level must define birds, blocks and targets."};
        return false;
    }
    *this = std::move(parsed);
    return true;
}

BirdObject::BirdObject(BirdKind kind, const NeuexpEngine::AnimationSet& animations)
    : birdKind(kind)
    , animationSet(animations)
{
    birdRadius = kind == BirdKind::Hammer ? 22.0F : 17.0F;
    setGroup("bird");
    setName(kind == BirdKind::Hammer ? "bird-hammer" : "bird-swift");

    NeuexpEngine::Collider col(NeuexpEngine::Circle{NeuexpEngine::Vector2{}, birdRadius});
    col.layer = BirdLayer;
    col.mask = GroundLayer | StructureLayer | BirdLayer | TargetLayer | SensorLayer;
    col.friction = 0.55F;
    col.restitution = kind == BirdKind::Hammer ? 0.18F : 0.34F;
    collider() = col;

    const float diameter = birdRadius * 2.35F;
    setDrawLayer(2);
    if (animationSet.select("idle")) {
        animationSet.current().size = NeuexpEngine::Size2{diameter, diameter};
        animationSet.current().transform.origin = NeuexpEngine::Vector2{diameter * 0.5F, diameter * 0.5F};
        visual() = animationSet.current();
    }
}

void BirdObject::setFlightState(BirdState value)
{
    flightState = value;
    stillSeconds = 0;
    if (value == BirdState::Flying) {
        animationSet.select("fly");
    } else if (value == BirdState::Aiming || value == BirdState::Queued || value == BirdState::Settled) {
        animationSet.select("idle");
    }
}

bool BirdObject::abilityAvailable() const
{
    if (flightState != BirdState::Flying || abilityUsed) {
        return false;
    }
    // Шершень делает рывок до первого столкновения, а бронежук может раскрутиться
    // в любой момент полёта, даже если уже задел конструкцию.
    return birdKind == BirdKind::Hammer || !impacted;
}

void BirdObject::triggerAbility()
{
    if (!abilityAvailable()) {
        return;
    }
    abilityUsed = true;
    animationSet.select("ability");
    if (birdKind == BirdKind::Swift) {
        NeuexpEngine::Vector2 direction = NeuexpEngine::normalized(body().velocity);
        if (NeuexpEngine::lengthSquared(direction) < 0.01F) {
            direction = NeuexpEngine::Vector2{1, 0};
        }
        const float currentSpeed = NeuexpEngine::length(body().velocity);
        const float boostedSpeed = std::max(currentSpeed * 1.55F, 920.0F);
        body().velocity = direction * boostedSpeed;
        body().wake();
    } else {
        // Раскрутка по часовой стрелке (+angularVelocity при +y вниз) длится 1 секунду.
        spinActive = true;
        spinTimer = 1.0F;
        body().angularVelocity = 32.0F;
        body().angularDamping = 0.01F;
        body().velocity.x += 180.0F;
        body().wake();
    }
}

void BirdObject::update(float deltaTime)
{
    setDrawOrder(transform().position.y);
    if (spinActive) {
        spinTimer = std::max(0.0F, spinTimer - deltaTime);
        if (spinTimer > 0 && flightState == BirdState::Flying) {
            body().angularVelocity = std::max(body().angularVelocity, 26.0F);
        } else {
            spinActive = false;
            body().angularDamping = 3.5F;
            if (flightState == BirdState::Flying) {
                animationSet.select("fly");
            }
        }
    }
    animationSet.update(deltaTime);
    if (visual().texture.isValid()) {
        const float diameter = birdRadius * 2.35F;
        animationSet.current().size = NeuexpEngine::Size2{diameter, diameter};
        animationSet.current().transform.origin = NeuexpEngine::Vector2{diameter * 0.5F, diameter * 0.5F};
        visual() = animationSet.current();
    }
}

BlockObject::BlockObject(BlockMaterial material, NeuexpEngine::Size2 size,
    const std::array<NeuexpEngine::Texture, 2>& textures)
    : blockMaterial(material)
    , materialTextures(textures)
    , blockSize(size)
{
    const MaterialTraits traits = traitsOf(material);
    hp = traits.hp;
    maxHp = traits.hp;
    setGroup("block");

    NeuexpEngine::Collider col(NeuexpEngine::Box{NeuexpEngine::Vector2{}, size, 0});
    col.layer = StructureLayer;
    col.mask = GroundLayer | StructureLayer | BirdLayer | TargetLayer | SensorLayer;
    col.friction = traits.friction;
    col.restitution = traits.restitution;
    collider() = col;

    NeuexpEngine::PhysicsBody bodySettings;
    bodySettings.type = NeuexpEngine::BodyType::Dynamic;
    bodySettings.density = traits.density;
    bodySettings.linearDamping = 0.06F;
    bodySettings.angularDamping = 0.14F;
    enablePhysics(bodySettings);
    setDrawLayer(1);
}

BlockMaterial BlockObject::material() const
{
    return blockMaterial;
}

float BlockObject::hitPoints() const
{
    return hp;
}

float BlockObject::maxHitPoints() const
{
    return maxHp;
}

bool BlockObject::applyDamage(float amount)
{
    if (amount <= 0 || hp <= 0) {
        return false;
    }
    hp = std::max(0.0F, hp - amount);
    return hp <= 0;
}

bool BlockObject::isDestroyed() const
{
    return hp <= 0;
}

int BlockObject::scoreValue() const
{
    return traitsOf(blockMaterial).score;
}

NeuexpEngine::Color BlockObject::debrisColor() const
{
    return traitsOf(blockMaterial).debris;
}

void BlockObject::draw(NeuexpEngine::Renderer2D& renderer) const
{
    const std::size_t stage = hp < maxHp * 0.55F ? 1 : 0;
    const NeuexpEngine::Texture& texture = materialTextures[stage];
    if (!texture.isValid()) {
        return;
    }
    const float healthRatio = std::clamp(hp / maxHp, 0.25F, 1.0F);
    NeuexpEngine::DrawOptions options;
    options.transform = transform().toAffine();
    options.layer = drawLayer();
    options.order = transform().position.y;
    options.color = NeuexpEngine::Color{1.0F, 0.85F + 0.15F * healthRatio, 0.85F + 0.15F * healthRatio, 1.0F};

    const NeuexpEngine::Rect bounds{-blockSize.width * 0.5F, -blockSize.height * 0.5F,
        blockSize.width, blockSize.height};
    NeuexpEngine::TextureSampling sampling;
    sampling.filter = NeuexpEngine::TextureFilter::Linear;
    if (blockMaterial == BlockMaterial::Crate) {
        // Квадратный ящик рисуется целиком с совпадающими пропорциями.
        renderer.drawTexture(texture, bounds, options, sampling);
    } else {
        // Длинные балки и колонны заполняются плиткой без растяжения рисунка материала.
        sampling.wrapX = NeuexpEngine::TextureWrap::Repeat;
        sampling.wrapY = NeuexpEngine::TextureWrap::Repeat;
        sampling.repeats = NeuexpEngine::Vector2{
            std::max(0.25F, blockSize.width / 64.0F),
            std::max(0.25F, blockSize.height / 64.0F)};
        renderer.drawTexture(texture, bounds, options, sampling);
    }

    NeuexpEngine::DrawOptions border;
    border.transform = transform().toAffine();
    border.layer = drawLayer();
    border.order = transform().position.y + 0.01F;
    border.lineWidth = 2.0F;
    border.color = blockMaterial == BlockMaterial::Ice
        ? NeuexpEngine::Color{0.35F, 0.65F, 0.82F, 0.9F}
        : NeuexpEngine::Color{0.20F, 0.15F, 0.11F, 0.85F};
    renderer.drawRectangle(bounds, border, NeuexpEngine::ShapeFill::Outline);
}

TargetObject::TargetObject(float radius, const NeuexpEngine::AnimationSet& animations)
    : animationSet(animations)
    , targetRadius(radius)
{
    setGroup("target");
    NeuexpEngine::Collider col(NeuexpEngine::Circle{NeuexpEngine::Vector2{}, radius});
    col.layer = TargetLayer;
    col.mask = GroundLayer | StructureLayer | BirdLayer | TargetLayer | SensorLayer;
    col.friction = 0.92F;
    col.restitution = 0.05F;
    collider() = col;

    NeuexpEngine::PhysicsBody bodySettings;
    bodySettings.type = NeuexpEngine::BodyType::Dynamic;
    bodySettings.density = 0.85F;
    bodySettings.linearDamping = 0.25F;
    bodySettings.angularDamping = 2.5F;
    enablePhysics(bodySettings);

    const float diameter = radius * 2.3F;
    setDrawLayer(1);
    if (animationSet.select("idle")) {
        animationSet.current().size = NeuexpEngine::Size2{diameter, diameter};
        animationSet.current().transform.origin = NeuexpEngine::Vector2{diameter * 0.5F, diameter * 0.5F};
        visual() = animationSet.current();
    }
}

bool TargetObject::applyDamage(float amount)
{
    if (amount <= 0 || hp <= 0) {
        return false;
    }
    hp = std::max(0.0F, hp - amount);
    hurtFlash = 0.35F;
    animationSet.select("hurt");
    return hp <= 0;
}

void TargetObject::update(float deltaTime)
{
    setDrawOrder(transform().position.y);
    if (hurtFlash > 0) {
        hurtFlash = std::max(0.0F, hurtFlash - deltaTime);
        if (hurtFlash <= 0 && hp > 0) {
            animationSet.select("idle");
        }
    }
    animationSet.update(deltaTime);
    if (visual().texture.isValid()) {
        const float diameter = targetRadius * 2.3F;
        animationSet.current().size = NeuexpEngine::Size2{diameter, diameter};
        animationSet.current().transform.origin = NeuexpEngine::Vector2{diameter * 0.5F, diameter * 0.5F};
        visual() = animationSet.current();
    }
}
}
