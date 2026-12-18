#include "hud.h"
#include "arena_objects.h"
#include "field.h"
#include "graphics/font.h"
#include "level.h"
#include "theme.h"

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

Hud::Hud(const Assets& gameAssets, const NE::Localization& gameLocalization, const NE::UiView& view)
    : assets(gameAssets)
    , localization(gameLocalization)
    , hudView(view)
{
}

bool Hud::drawHud(NE::Renderer2D& renderer, const Arena& arena, int best, bool playing,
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

    NE::TextDrawOptions caption;
    caption.layout.scale = textScale;
    caption.draw.layer = 2;
    caption.draw.color = TextSoft;
    caption.filter = filter;
    NE::TextDrawOptions heading = caption;
    heading.draw.color = Accent;
    NE::TextDrawOptions score = caption;
    score.draw.color = Warm;

    if (!renderer.drawText(assets.bodyFont, "VITRAGE", at(40, 98), error, heading)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 128, 168, 1);
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.level"), at(40, 136), error, caption)) {
        return false;
    }

    NE::TextDrawOptions number = caption;
    number.draw.color = TextMain;
    if (!renderer.drawText(assets.titleFont, levelNumberText, at(40, 161), error, number)) {
        return false;
    }

    NE::TextDrawOptions levelName = heading;
    levelName.layout.width = 166;
    if (!renderer.drawText(assets.bodyFont, levelNameText, at(40, 214), error, levelName)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 270, 168, 1);
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.score"), at(40, 278), error, caption)) {
        return false;
    }

    if (!renderer.drawText(assets.titleFont, scoreText, at(40, 303), error, score)) {
        return false;
    }
    if (arena.combo() > 0) {
        const std::string comboText = localization.text("hud.combo") + " x" + std::to_string(arena.combo());
        NE::TextDrawOptions combo = caption;
        combo.draw.color = arena.combo() > 1 ? Warm : TextSoft;
        if (!renderer.drawText(assets.bodyFont, comboText, at(40, 357), error, combo)) {
            return false;
        }
    }
    drawSeparator(renderer, originX + 40, originY + 389, 168, 1);
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.lives"), at(40, 397), error, caption)) {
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
    NE::TextDrawOptions footer = caption;
    footer.layout.width = 176;
    footer.draw.color = NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.90F};
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.footer"), at(40, 646), error, footer)) {
        return false;
    }

    if (!renderer.drawText(assets.bodyFont, localization.text("hud.effects"), at(1072, 98), error, heading)) {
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
        NE::TextDrawOptions name = caption;
        name.layout.width = 130;
        name.draw.color = nameColor;
        if (!renderer.drawText(assets.bodyFont, localization.text(upgradeNameKey(kind)),
                at(1102, rowY), error, name)) {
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
        NE::TextDrawOptions timer = caption;
        timer.layout.width = 50;
        timer.layout.alignment = NE::TextAlignment::Right;
        timer.draw.color = active ? tint : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.80F};
        if (!renderer.drawText(assets.bodyFont, remainingText, at(1182, secondLineY), error, timer)) {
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
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.progress"), at(1072, 400), error, caption)) {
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
    NE::TextDrawOptions detail = caption;
    detail.layout.width = 160;
    const std::string blockCount = localization.text("hud.blocks") + ": "
        + std::to_string(arena.blocksTotal() - arena.blocksRemaining()) + " / "
        + std::to_string(arena.blocksTotal());
    if (!renderer.drawText(assets.bodyFont, blockCount, at(1072, 442), error, detail)) {
        return false;
    }
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.best"), at(1072, 474), error, caption)) {
        return false;
    }

    if (!renderer.drawText(assets.titleFont, formatNumber(best), at(1072, 500), error, score)) {
        return false;
    }

    drawSeparator(renderer, originX + 1072, originY + 557, 160, 1);
    if (!renderer.drawText(assets.bodyFont, localization.text("hud.controls"), at(1072, 565), error, caption)) {
        return false;
    }

    if (!renderer.drawText(assets.bodyFont, localization.text("hud.controlsMove"), at(1072, 594), error, detail)) {
        return false;
    }

    if (!renderer.drawText(assets.bodyFont, localization.text("hud.controlsLaunch"),
            at(1072, 618), error, detail)) {
        return false;
    }

    if (!renderer.drawText(assets.bodyFont, localization.text("hud.controlsPause"),
            at(1072, 642), error, detail)) {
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
        NE::TextDrawOptions hint = caption;
        hint.layout.width = 384;
        hint.layout.alignment = NE::TextAlignment::Center;
        hint.draw.color = NE::Color{1.0F, 0.965F, 0.886F, pulse};
        hint.draw.layer = 3;
        if (!renderer.drawText(assets.bodyFont, localization.text("hud.launchHint"), at(448, 573), error, hint)) {
            return false;
        }
    }
    return true;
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
