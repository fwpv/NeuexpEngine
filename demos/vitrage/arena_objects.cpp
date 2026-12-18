#include "arena_objects.h"
#include "assets.h"
#include "field.h"
#include "graphics/renderer.h"
#include "level.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr float KeyboardPaddleSpeed = 900;
constexpr float PointerPaddleFollow = 30;
constexpr NE::Color Ink{Theme::Ink};
constexpr NE::Color Paper{Theme::Paper};
constexpr NE::Color Vermilion{Theme::Vermilion};
using Theme::Plum;

constexpr NE::CollisionLayer BlockLayer = 1U << 0;
constexpr NE::CollisionLayer PaddleLayer = 1U << 1;
constexpr NE::CollisionLayer UpgradeLayer = 1U << 2;

void drawCapsule(NE::Renderer2D& renderer, NE::Vector2 center, float width, float height, NE::Color color,
    int layer, float order)
{
    NE::DrawOptions options;
    options.color = color;
    options.layer = layer;
    options.order = order;
    if (width <= height) {
        renderer.drawCircle(NE::Circle{center, std::min(width, height) * 0.5F}, options, NE::ShapeFill::Filled, 24);
        return;
    }
    const float radius = height * 0.5F;
    const float half = width * 0.5F;
    renderer.drawRectangle(NE::Rect{center.x - half + radius, center.y - radius, width - 2 * radius, height}, options);
    renderer.drawCircle(NE::Circle{NE::Vector2{center.x - half + radius, center.y}, radius}, options,
        NE::ShapeFill::Filled, 24);
    renderer.drawCircle(NE::Circle{NE::Vector2{center.x + half - radius, center.y}, radius}, options,
        NE::ShapeFill::Filled, 24);
}
}

bool Ball::bounce(const NE::GameObject& object, NE::Manifold& contact)
{
    if (!NE::collide(NE::CollisionShape{NE::Circle{position, BallRadius}},
            object.collider().worldShape(object.transform()), contact)) {
        return false;
    }
    const float approach = NE::dot(velocity, contact.normal);
    if (approach <= 0) {
        return false;
    }
    position -= contact.normal * (contact.depth + 0.2F);
    velocity -= 2.0F * approach * contact.normal;
    return true;
}

BlockObject::BlockObject(BlockKind kind, const BlockVisual& art)
    : blockKind(kind)
    , frames(art.frames)
    , glow(art.glow)
    , maximumHitPoints(blockHitPoints(kind))
    , hitPoints(maximumHitPoints)
{
    setGroup(Group);
    setDrawLayer(2);
    for (NE::Sprite& frame : frames) {
        frame.size = NE::Size2{BlockWidth, BlockHeight};
        frame.transform.origin = NE::Vector2{BlockWidth * 0.5F, BlockHeight * 0.5F};
    }
    NE::Collider collision(NE::Box{NE::Vector2{}, NE::Size2{BlockWidth, BlockHeight}, 0});
    collision.layer = BlockLayer;
    collision.mask = 0;
    collider() = collision;
}

BlockKind BlockObject::kind() const
{
    return blockKind;
}

bool BlockObject::isAnchor() const
{
    return blockKind == BlockKind::Anchor;
}

bool BlockObject::destroyed() const
{
    return !isAnchor() && hitPoints == 0;
}

void BlockObject::hit()
{
    if (!isAnchor() && hitPoints > 0) {
        --hitPoints;
        flash = 1;
    }
}

void BlockObject::setFilter(NE::TextureFilter filter)
{
    for (NE::Sprite& frame : frames) {
        frame.filter = filter;
    }
}

void BlockObject::update(float deltaTime)
{
    flash = std::max(0.0F, flash - deltaTime * 7.0F);
}

void BlockObject::draw(NE::Renderer2D& renderer) const
{
    const NE::Vector2 center = transform().position;
    const int stage = std::clamp(maximumHitPoints - hitPoints, 0, 2);
    NE::DrawOptions glowOptions;
    glowOptions.color = glow;
    glowOptions.color.alpha = 0.08F + 0.18F * flash;
    glowOptions.layer = drawLayer() - 1;
    glowOptions.order = -1;
    renderer.drawRectangle(NE::Rect{center.x - BlockWidth * 0.5F - 3, center.y - BlockHeight * 0.5F - 3,
        BlockWidth + 6, BlockHeight + 6}, glowOptions);

    NE::DrawOptions options;
    options.transform = transform().toAffine();
    options.layer = drawLayer();
    NE::Sprite sprite = frames[static_cast<std::size_t>(stage)];
    renderer.drawSprite(sprite, options);

    if (flash > 0) {
        NE::DrawOptions flashOptions;
        flashOptions.color = NE::Color{1, 1, 1, flash * 0.45F};
        flashOptions.layer = drawLayer();
        flashOptions.order = 1;
        renderer.drawRectangle(NE::Rect{center.x - BlockWidth * 0.5F, center.y - BlockHeight * 0.5F,
            BlockWidth, BlockHeight}, flashOptions);
    }
}

PaddleObject::PaddleObject()
{
    setGroup("paddle");
    setDrawLayer(4);
    setPose(NE::Vector2{(InteriorLeft + InteriorRight) * 0.5F, PaddleY});
    // Сенсор платформы ловит улучшения через физику сцены. Отскок шара
    // рассчитывается отдельно, чтобы угол вылета зависел от точки удара.
    NE::Collider collision(NE::Box{NE::Vector2{}, NE::Size2{width, PaddleHeight}, 0});
    collision.layer = PaddleLayer;
    collision.mask = UpgradeLayer;
    collision.trigger = true;
    collider() = collision;
}

void PaddleObject::setWidth(float value)
{
    if (value == width) {
        return;
    }
    width = value;
    collider().shape = NE::Box{NE::Vector2{}, NE::Size2{width, PaddleHeight}, 0};
}

float PaddleObject::velocityX() const
{
    return velocity;
}

float PaddleObject::widthValue() const
{
    return width;
}

void PaddleObject::setLaser(bool active)
{
    laser = active;
}

void PaddleObject::pulse()
{
    pulseStrength = 1;
}

void PaddleObject::update(float deltaTime)
{
    pulseStrength = std::max(0.0F, pulseStrength - deltaTime * 6.0F);
}

void PaddleObject::draw(NE::Renderer2D& renderer) const
{
    const NE::Vector2 center = transform().position;
    const NE::Color glow = Vermilion;
    drawCapsule(renderer, center, width + 18, PaddleHeight + 12,
        NE::Color{glow.red, glow.green, glow.blue, 0.10F + 0.12F * pulseStrength}, drawLayer() - 1, 0);
    drawCapsule(renderer, center, width, PaddleHeight, Ink, drawLayer(), 0);
    drawCapsule(renderer, center, width - 8, PaddleHeight - 5,
        NE::Color{0.80F + 0.12F * pulseStrength, 0.34F + 0.14F * pulseStrength,
            0.19F + 0.08F * pulseStrength, 1}, drawLayer(), 1);
    NE::DrawOptions highlight;
    highlight.color = NE::Color{Paper.red, Paper.green, Paper.blue, 0.55F + 0.25F * pulseStrength};
    highlight.layer = drawLayer();
    highlight.order = 2;
    renderer.drawRectangle(NE::Rect{center.x - width * 0.5F + 11, center.y - PaddleHeight * 0.5F + 2.5F,
        width - 22, 2}, highlight);
    if (laser) {
        for (float direction : {-1.0F, 1.0F}) {
            const NE::Vector2 cannon{center.x + direction * (width * 0.5F - 11), center.y - PaddleHeight * 0.5F - 2};
            NE::DrawOptions glowOptions;
            glowOptions.color = NE::Color{Plum.red, Plum.green, Plum.blue, 0.24F};
            glowOptions.layer = drawLayer();
            glowOptions.order = 3;
            renderer.drawCircle(NE::Circle{cannon, 7}, glowOptions, NE::ShapeFill::Filled, 20);
            NE::DrawOptions coreOptions;
            coreOptions.color = Paper;
            coreOptions.layer = drawLayer();
            coreOptions.order = 4;
            renderer.drawCircle(NE::Circle{cannon, 2.6F}, coreOptions, NE::ShapeFill::Filled, 16);
        }
    }
}

void PaddleObject::setPointerTarget(float worldX, bool active)
{
    pointerX = worldX;
    pointerActive = active;
}

void PaddleObject::setKeyboardAxis(float axis)
{
    keyboardAxis = std::clamp(axis, -1.0F, 1.0F);
    if (keyboardAxis != 0) {
        pointerActive = false;
    }
}

void PaddleObject::move(float deltaTime, bool wide)
{
    const float previousX = transform().position.x;
    float centerX = previousX;
    if (keyboardAxis != 0) {
        pointerActive = false;
        centerX += keyboardAxis * KeyboardPaddleSpeed * deltaTime;
    } else if (pointerActive) {
        const float amount = 1.0F - std::exp(-PointerPaddleFollow * deltaTime);
        centerX += (pointerX - centerX) * amount;
    }
    const float half = width * 0.5F;
    centerX = std::clamp(centerX, InteriorLeft + half, InteriorRight - half);
    velocity = deltaTime > 0 ? (centerX - previousX) / deltaTime : 0;

    const float widthAmount = std::min(1.0F, deltaTime * 12.0F);
    const float targetWidth = PaddleBaseWidth * (wide ? PaddleWideScale : 1.0F);
    setWidth(width + (targetWidth - width) * widthAmount);
    const float newHalf = width * 0.5F;
    transform().position.x = std::clamp(centerX, InteriorLeft + newHalf, InteriorRight - newHalf);
}

UpgradeObject::UpgradeObject(UpgradeKind kind, const NE::Animation& art, NE::Vector2 velocity)
    : pickupKind(kind)
    , animation(art)
    , tint(upgradeColor(kind))
{
    setGroup("upgrade");
    setDrawLayer(5);
    animation.size = NE::Size2{34, 34};
    animation.transform.origin = NE::Vector2{17, 17};
    animation.transform.rotation = 0;
    animation.play();
    // Улучшение падает под действием физики сцены и ловится сенсором платформы.
    NE::Collider collision(NE::Circle{NE::Vector2{}, 15});
    collision.layer = UpgradeLayer;
    collision.mask = PaddleLayer;
    collider() = collision;
    NE::PhysicsBody settings;
    settings.type = NE::BodyType::Dynamic;
    settings.linearDamping = 1.0F;
    settings.angularDamping = 1.0F;
    settings.gravityScale = 0.55F;
    settings.velocity = velocity;
    enablePhysics(settings);
}

void UpgradeObject::update(float deltaTime)
{
    age += deltaTime;
    animation.update(deltaTime);
}

UpgradeKind UpgradeObject::kind() const
{
    return pickupKind;
}

void UpgradeObject::setFilter(NE::TextureFilter filter)
{
    animation.filter = filter;
}

void UpgradeObject::draw(NE::Renderer2D& renderer) const
{
    NE::DrawOptions glowOptions;
    glowOptions.color = tint;
    glowOptions.color.alpha = 0.10F + 0.05F * std::sin(age * 5.0F);
    glowOptions.layer = drawLayer() - 1;
    glowOptions.order = 2;
    renderer.drawCircle(NE::Circle{transform().position, 22}, glowOptions, NE::ShapeFill::Filled, 24);
    NE::DrawOptions options;
    options.transform = transform().toAffine();
    options.layer = drawLayer();
    renderer.drawSprite(animation, options);
}
}
