#include "overlay.h"
#include "level.h"
#include "types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr NE::Color Ink{Theme::Ink};
constexpr NE::Color TextMain{Theme::Ink};
constexpr NE::Color TextSoft{Theme::InkSoft};
constexpr NE::Color Accent{Theme::Vermilion};
constexpr NE::Color Teal{Theme::Teal};
constexpr NE::Color Warm{Theme::Ochre};
constexpr float HudPanelWidth = 192;
constexpr float HudPanelTop = 90;
constexpr float HudPanelHeight = 600;
constexpr std::array<UpgradeKind, 4> TimedUpgrades{
    UpgradeKind::Wide, UpgradeKind::Laser, UpgradeKind::Slow, UpgradeKind::Shield};

void drawSpriteInRect(NE::Renderer2D& renderer, NE::Sprite sprite, const NE::Rect& bounds, NE::Color tint,
    int layer, float order)
{
    sprite.size = bounds.size;
    sprite.transform.position = bounds.position;
    sprite.transform.origin = NE::Vector2{};
    sprite.transform.rotation = 0;
    sprite.transform.scale = NE::Vector2{1, 1};
    sprite.color = tint;
    NE::DrawOptions options;
    options.layer = layer;
    options.order = order;
    renderer.drawSprite(sprite, options);
}

void drawPanel(NE::Renderer2D& renderer, float x, float y, float width, float height, int layer)
{
    NE::DrawOptions options;
    options.layer = layer;
    renderer.drawGradientRectangle(NE::Rect{x, y, width, height},
        NE::Color{0.992F, 0.965F, 0.902F, 0.97F}, NE::Color{0.918F, 0.851F, 0.733F, 0.97F}, options);
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
    options.order = 1;
    renderer.drawRectangle(NE::Rect{x, y, width, 2}, options);
    renderer.drawRectangle(NE::Rect{x, y + height - 2, width, 2}, options);
    renderer.drawRectangle(NE::Rect{x, y + 2, 2, height - 4}, options);
    renderer.drawRectangle(NE::Rect{x + width - 2, y + 2, 2, height - 4}, options);
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
    renderer.drawRectangle(NE::Rect{x + 7, y + 7, width - 14, 1}, options);
    renderer.drawRectangle(NE::Rect{x + 7, y + height - 8, width - 14, 1}, options);
    renderer.drawRectangle(NE::Rect{x + 7, y + 8, 1, height - 16}, options);
    renderer.drawRectangle(NE::Rect{x + width - 8, y + 8, 1, height - 16}, options);
    options.color = Accent;
    options.order = 2;
    renderer.drawRectangle(NE::Rect{x + 9, y + 6, 26, 3}, options);
    renderer.drawRectangle(NE::Rect{x + width - 35, y + height - 9, 26, 3}, options);
}

void drawSeparator(NE::Renderer2D& renderer, float x, float y, float width, int layer)
{
    NE::DrawOptions options;
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
    options.layer = layer;
    options.order = 3;
    renderer.drawRectangle(NE::Rect{x, y, width, 1}, options);
}
}

Overlay::Overlay(const Assets& gameAssets, const NE::Localization& gameLocalization, const NE::UiView& view)
    : assets(gameAssets)
    , localization(gameLocalization)
    , hudView(view)
{
}

bool Overlay::drawText(NE::Renderer2D& renderer, Label& label, const NE::BitmapFont& font,
    std::string_view text, NE::Vector2 position, float scale, NE::Color color, NE::TextAlignment alignment,
    float wrapWidth, int layer, NE::ResourceError& error)
{
    if (label.scale != scale || label.text != text) {
        NE::TextLayoutOptions options;
        options.width = wrapWidth;
        options.scale = scale;
        options.alignment = alignment;
        if (!label.layout.build(font, text, error, options)) {
            return false;
        }
        label.text = text;
        label.scale = scale;
    }
    NE::DrawOptions draw;
    draw.color = color;
    draw.layer = layer;
    renderer.drawText(label.layout, position, draw, filter);
    return true;
}

bool Overlay::drawMenuBackground(NE::Renderer2D& renderer, float realTime, NE::ResourceError& error)
{
    NE::DrawOptions background;
    background.layer = -20;
    renderer.drawTexture(assets.backdrop, NE::Rect{0, 0, ReferenceWidth, ReferenceHeight}, background);

    // Медленно плывущие кристаллы поддерживают атмосферу, не мешая чтению меню.
    struct FloatingBlock
    {
        BlockKind kind;
        NE::Vector2 position;
        float scale;
        float rotation;
        float alpha;
    };
    const std::array<FloatingBlock, 5> floating{{
        FloatingBlock{BlockKind::Crystal, NE::Vector2{548, 530}, 2.15F, -0.20F, 0.83F},
        FloatingBlock{BlockKind::Hard, NE::Vector2{690, 596}, 1.45F, 0.34F, 0.68F},
        FloatingBlock{BlockKind::Gift, NE::Vector2{156, 604}, 1.50F, 0.12F, 0.65F},
        FloatingBlock{BlockKind::Core, NE::Vector2{404, 636}, 1.25F, -0.42F, 0.62F},
        FloatingBlock{BlockKind::Explosive, NE::Vector2{688, 472}, 0.92F, 0.50F, 0.68F},
    }};
    for (std::size_t index = 0; index < floating.size(); ++index) {
        const FloatingBlock& item = floating[index];
        const BlockVisual& art = assets.blocks[blockVisualIndex(item.kind)];
        NE::Sprite sprite = art.frames[0];
        sprite.size = NE::Size2{BlockWidth * item.scale, BlockHeight * item.scale};
        sprite.transform.origin = NE::Vector2{sprite.size.width * 0.5F, sprite.size.height * 0.5F};
        sprite.transform.position = item.position + NE::Vector2{0,
            std::sin(realTime * 0.55F + static_cast<float>(index) * 1.7F) * 5.0F};
        sprite.transform.rotation = item.rotation
            + std::sin(realTime * 0.30F + static_cast<float>(index)) * 0.045F;
        sprite.color = NE::Color{1, 1, 1, item.alpha};
        NE::DrawOptions spriteOptions;
        spriteOptions.layer = -12;
        renderer.drawSprite(sprite, spriteOptions);
    }

    // Глифы заголовка масштабируются плавно вместе с окном, но не мельче
    // исходных размеров, поэтому блок собирается по фактическим высотам строк.
    const float viewScale = hudView.uiToScreenTransform.m00;
    auto scaledFont = [viewScale](float desired, int minimum) {
        return std::max(desired * viewScale, static_cast<float>(minimum)) / viewScale;
    };
    const float titleScale = scaledFont(1.95F, 2);
    const float taglineScale = scaledFont(0.92F, 1);
    const float descriptionScale = scaledFont(0.92F, 1);
    float cursorY = 176.0F;

    if (!drawText(renderer, kicker, assets.titleFont, localization.text("menu.kicker"), NE::Vector2{116, cursorY},
            taglineScale, NE::Color{Teal.red, Teal.green, Teal.blue, 0.95F}, NE::TextAlignment::Left, 0, -4, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * taglineScale + 8.0F;

    if (!drawText(renderer, title, assets.titleFont, "VITRAGE", NE::Vector2{112, cursorY}, titleScale,
            Accent, NE::TextAlignment::Left, 0, -4, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * titleScale + 6.0F;

    if (!drawText(renderer, tagline, assets.titleFont, localization.text("menu.tagline"), NE::Vector2{116, cursorY},
            taglineScale, NE::Color{Teal.red, Teal.green, Teal.blue, 0.95F}, NE::TextAlignment::Left, 0, -4, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * taglineScale + 8.0F;

    // Акцентная линия под заголовком.
    NE::DrawOptions line;
    line.color = Accent;
    line.layer = -3;
    renderer.drawRectangle(NE::Rect{116, cursorY, 124, 3}, line);
    line.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.35F};
    renderer.drawRectangle(NE::Rect{248, cursorY, 58, 3}, line);
    const std::array<NE::Color, 3> diamondColors{{
        NE::Color{0.910F, 0.670F, 0.190F, 0.90F},
        NE::Color{0.141F, 0.545F, 0.533F, 0.80F},
        NE::Color{0.847F, 0.298F, 0.180F, 0.70F},
    }};
    for (int index = 0; index < 3; ++index) {
        const float cx = 330.0F + static_cast<float>(index) * 18.0F;
        const float size = 4.0F - static_cast<float>(index) * 0.7F;
        NE::Polygon diamond{
            NE::Vector2{cx, cursorY + 1 - size}, NE::Vector2{cx + size, cursorY + 1},
            NE::Vector2{cx, cursorY + 1 + size}, NE::Vector2{cx - size, cursorY + 1},
        };
        NE::DrawOptions diamondOptions;
        diamondOptions.color = diamondColors[static_cast<std::size_t>(index)];
        diamondOptions.layer = -3;
        renderer.drawPolygon(diamond, diamondOptions);
    }
    cursorY += 12.0F;

    if (!drawText(renderer, description, assets.bodyFont, localization.text("menu.description"), NE::Vector2{116, cursorY},
            descriptionScale, NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.95F},
            NE::TextAlignment::Left, 430, -4, error)) {
        return false;
    }
    return true;
}

bool Overlay::drawHud(NE::Renderer2D& renderer, const Arena& arena, int best, bool playing,
    float realTime, NE::ResourceError& error)
{
    const float uiScale = hudView.uiToScreenTransform.m00;
    renderer.setUiView(hudView);
    const float originX = std::max(0.0F, (hudView.size.width - ReferenceWidth) * 0.5F);
    const float originY = std::max(0.0F, (hudView.size.height - ReferenceHeight) * 0.5F);
    auto at = [originX, originY](float x, float y) { return NE::Vector2{originX + x, originY + y}; };
    // Как и в меню, текст масштабируется плавно, но не мельче исходного размера.
    // textScale переводит масштаб текста в логические единицы HUD.
    const float textScale = std::max(1.0F, uiScale) / uiScale;
    const float bodyHeight = assets.bodyFont.lineHeight() * textScale;

    drawPanel(renderer, originX + 28, originY + HudPanelTop, HudPanelWidth, HudPanelHeight, 0);
    drawPanel(renderer, originX + 1060, originY + HudPanelTop, HudPanelWidth, HudPanelHeight, 0);

    const LevelData& level = arena.level();
    const std::string levelNumberText = twoDigits(level.number) + " / " + twoDigits(LevelCount);
    const std::string levelNameText = localization.text(levelNameKey(level.number));
    const std::string scoreText = formatNumber(arena.score());

    if (!drawText(renderer, heading, assets.bodyFont, "VITRAGE", at(40, 98), textScale, Accent,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 128, 168, 1);
    if (!drawText(renderer, levelCaption, assets.bodyFont, localization.text("hud.level"), at(40, 136), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)
        || !drawText(renderer, levelNumber, assets.titleFont, levelNumberText, at(40, 161), textScale, TextMain,
            NE::TextAlignment::Left, 0, 2, error)
        || !drawText(renderer, levelName, assets.bodyFont, levelNameText, at(40, 214), textScale, Accent,
            NE::TextAlignment::Left, 166, 2, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 270, 168, 1);
    if (!drawText(renderer, scoreCaption, assets.bodyFont, localization.text("hud.score"), at(40, 278), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)
        || !drawText(renderer, score, assets.titleFont, scoreText, at(40, 303), textScale, Warm,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }
    if (arena.combo() > 0) {
        const std::string comboText = localization.text("hud.combo") + " x" + std::to_string(arena.combo());
        if (!drawText(renderer, combo, assets.bodyFont, comboText, at(40, 357), textScale,
                arena.combo() > 1 ? Warm : TextSoft, NE::TextAlignment::Left, 0, 2, error)) {
            return false;
        }
    }
    drawSeparator(renderer, originX + 40, originY + 389, 168, 1);
    if (!drawText(renderer, lives, assets.bodyFont, localization.text("hud.lives"), at(40, 397), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }
    for (int index = 0; index < MaximumLives; ++index) {
        const float cx = originX + 48.0F + static_cast<float>(index) * 23.0F;
        const float cy = originY + 445.0F;
        const bool alive = index < arena.lives();
        const NE::Color color = alive ? Teal
            : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.32F};
        const NE::Polygon diamond{
            NE::Vector2{cx, cy - 7.5F}, NE::Vector2{cx + 6.0F, cy},
            NE::Vector2{cx, cy + 7.5F}, NE::Vector2{cx - 6.0F, cy},
        };
        NE::DrawOptions diamondOptions;
        diamondOptions.color = color;
        diamondOptions.layer = 2;
        renderer.drawPolygon(diamond, diamondOptions, alive ? NE::ShapeFill::Filled : NE::ShapeFill::Outline);
    }
    if (!drawText(renderer, footer, assets.bodyFont, localization.text("hud.footer"), at(40, 646), textScale,
            NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.90F}, NE::TextAlignment::Left, 176, 2, error)) {
        return false;
    }

    if (!drawText(renderer, effects, assets.bodyFont, localization.text("hud.effects"), at(1072, 98), textScale, Accent,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 1072, originY + 128, 160, 1);
    for (std::size_t index = 0; index < TimedUpgrades.size(); ++index) {
        const UpgradeKind kind = TimedUpgrades[index];
        const float remaining = arena.effectRemaining(kind);
        const bool active = remaining > 0;
        const float rowY = 136.0F + static_cast<float>(index) * 62.0F;
        const NE::Color tint = upgradeColor(kind);
        const NE::Color iconColor = active ? NE::Color{1, 1, 1, 1} : NE::Color{1, 1, 1, 0.32F};
        drawSpriteInRect(renderer, assets.upgrades[upgradeVisualIndex(kind)],
            NE::Rect{originX + 1072, originY + rowY, 24, 24}, iconColor, 2, 0);
        const NE::Color nameColor = active ? TextMain
            : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.80F};
        if (!drawText(renderer, effectNames[index], assets.bodyFont, localization.text(upgradeNameKey(kind)),
                at(1102, rowY), textScale, nameColor, NE::TextAlignment::Left, 130, 2, error)) {
            return false;
        }
        std::string remainingText;
        if (active) {
            remainingText = std::to_string(static_cast<int>(std::ceil(remaining))) + " "
                + localization.text("hud.seconds");
        } else {
            remainingText = "—";
        }
        const float secondLineY = rowY + bodyHeight + 4.0F;
        // Ширина нужна для выравнивания: при width = 0 TextLayout не сдвигает строку.
        if (!drawText(renderer, effectTimers[index], assets.bodyFont, remainingText, at(1182, secondLineY), textScale,
                active ? tint : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.80F},
                NE::TextAlignment::Right,
                50, 2, error)) {
            return false;
        }
        NE::DrawOptions bar;
        bar.layer = 2;
        bar.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.16F};
        const float barY = secondLineY + bodyHeight * 0.5F - 2.0F;
        renderer.drawRectangle(NE::Rect{originX + 1102, originY + barY, 74, 4}, bar);
        if (active) {
            const float maximum = upgradeDuration(kind);
            const float fraction = maximum > 0 ? std::clamp(remaining / maximum, 0.0F, 1.0F) : 0;
            bar.color = tint;
            renderer.drawRectangle(NE::Rect{originX + 1102, originY + barY, 74 * fraction, 4}, bar);
        }
    }

    drawSeparator(renderer, originX + 1072, originY + 392, 160, 1);
    if (!drawText(renderer, progress, assets.bodyFont, localization.text("hud.progress"), at(1072, 400), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }
    {
        const int total = std::max(1, arena.blocksTotal());
        const int destroyed = total - arena.blocksRemaining();
        const float fraction = std::clamp(static_cast<float>(destroyed) / static_cast<float>(total), 0.0F, 1.0F);
        NE::DrawOptions bar;
        bar.layer = 2;
        bar.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.16F};
        renderer.drawRectangle(NE::Rect{originX + 1072, originY + 430, 160, 6}, bar);
        bar.color = Teal;
        renderer.drawRectangle(NE::Rect{originX + 1072, originY + 430, 160 * fraction, 6}, bar);
    }
    if (!drawText(renderer, blocks, assets.bodyFont, localization.text("hud.blocks") + ": "
            + std::to_string(arena.blocksTotal() - arena.blocksRemaining()) + " / "
            + std::to_string(arena.blocksTotal()), at(1072, 442), textScale, TextSoft,
            NE::TextAlignment::Left, 160, 2, error)) {
        return false;
    }
    if (!drawText(renderer, bestCaption, assets.bodyFont, localization.text("hud.best"), at(1072, 474), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)
        || !drawText(renderer, bestScore, assets.titleFont, formatNumber(best), at(1072, 500), textScale, Warm,
            NE::TextAlignment::Left, 0, 2, error)) {
        return false;
    }

    drawSeparator(renderer, originX + 1072, originY + 557, 160, 1);
    if (!drawText(renderer, controls, assets.bodyFont, localization.text("hud.controls"), at(1072, 565), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, error)
        || !drawText(renderer, controlsMove, assets.bodyFont, localization.text("hud.controlsMove"), at(1072, 594), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, error)
        || !drawText(renderer, controlsLaunch, assets.bodyFont, localization.text("hud.controlsLaunch"), at(1072, 618), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, error)
        || !drawText(renderer, controlsPause, assets.bodyFont, localization.text("hud.controlsPause"), at(1072, 642), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, error)) {
        return false;
    }

    if (arena.waitingForLaunch() && playing) {
        const float pulse = 0.72F + 0.24F * std::sin(realTime * 4.2F);
        NE::DrawOptions pill;
        pill.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
        pill.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 34}, pill);
        NE::DrawOptions edge;
        edge.color = NE::Color{1.0F, 0.965F, 0.886F, 0.35F};
        edge.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 1}, edge);
        if (!drawText(renderer, launchHint, assets.bodyFont, localization.text("hud.launchHint"),
                at(448, 573), textScale, NE::Color{1.0F, 0.965F, 0.886F, pulse}, NE::TextAlignment::Center,
                384, 3, error)) {
            return false;
        }
    }
    return true;
}

void Overlay::drawShade(NE::Renderer2D& renderer, float alpha) const
{
    renderer.setUiView(hudView);
    NE::DrawOptions options;
    options.color = NE::Color{0.100F, 0.080F, 0.120F, alpha};
    options.layer = 0;
    renderer.drawRectangle(NE::Rect{0, 0, hudView.size.width, hudView.size.height}, options);
}

}
