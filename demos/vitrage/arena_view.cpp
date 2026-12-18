#include "arena_view.h"
#include "field.h"
#include "theme.h"

#include <cmath>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr NE::Color Ink{Theme::Ink};
constexpr NE::Color Paper{Theme::Paper};
constexpr NE::Color Vermilion{Theme::Vermilion};
constexpr NE::Color Teal{Theme::Teal};
using Theme::Plum;
}

void drawFieldFrame(NE::Renderer2D& renderer)
{
    NE::DrawOptions shade;
    shade.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.08F};
    shade.layer = 1;
    shade.order = -20;
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, FieldRight - FieldLeft + 10, 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldBottom - 5, FieldRight - FieldLeft + 10, 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldRight - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, shade);

    NE::DrawOptions edge;
    edge.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
    edge.layer = 1;
    edge.order = -15;
    constexpr float Border = 2;
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, FieldRight - FieldLeft, Border}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldBottom - Border, FieldRight - FieldLeft, Border}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, Border, FieldBottom - FieldTop}, edge);
    renderer.drawRectangle(NE::Rect{FieldRight - Border, FieldTop, Border, FieldBottom - FieldTop}, edge);

    NE::DrawOptions inner;
    inner.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
    inner.layer = 1;
    inner.order = -16;
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldTop + 8, FieldRight - FieldLeft - 16, 1}, inner);
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldBottom - 9, FieldRight - FieldLeft - 16, 1}, inner);
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldTop + 9, 1, FieldBottom - FieldTop - 18}, inner);
    renderer.drawRectangle(NE::Rect{FieldRight - 9, FieldTop + 9, 1, FieldBottom - FieldTop - 18}, inner);

    NE::DrawOptions corner;
    corner.color = Vermilion;
    corner.layer = 1;
    corner.order = -10;
    constexpr float Length = 24;
    constexpr float Thickness = 3;
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldTop - 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldTop - 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Length + 4, FieldTop - 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Thickness + 4, FieldTop - 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldBottom - Thickness + 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldBottom - Length + 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Length + 4, FieldBottom - Thickness + 4, Length, Thickness},
        corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Thickness + 4, FieldBottom - Length + 4, Thickness, Length},
        corner);
}

void drawBalls(NE::Renderer2D& renderer, const std::vector<Ball>& balls)
{
    for (const Ball& ball : balls) {
        const NE::Vector2 center = ball.position;
        const float speed = NE::length(ball.velocity);
        if (!ball.attached && speed > 1) {
            const NE::Vector2 direction = ball.velocity / speed;
            for (int ghost = 1; ghost <= 4; ++ghost) {
                NE::DrawOptions options;
                options.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue,
                    0.14F / static_cast<float>(ghost)};
                options.layer = 6;
                options.order = -4 + static_cast<float>(ghost);
                renderer.drawCircle(NE::Circle{center - direction * (static_cast<float>(ghost) * 11),
                    BallRadius * (1.0F - 0.10F * static_cast<float>(ghost))}, options, NE::ShapeFill::Filled, 20);
            }
        }
        NE::DrawOptions glow;
        glow.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue, 0.10F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius * 2.8F}, glow, NE::ShapeFill::Filled, 24);
        glow.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue, 0.15F};
        renderer.drawCircle(NE::Circle{center, BallRadius * 1.65F}, glow, NE::ShapeFill::Filled, 24);

        NE::DrawOptions core;
        core.color = Paper;
        core.layer = 7;
        core.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius}, core, NE::ShapeFill::Filled, 24);
        core.color = Ink;
        core.layer = 7;
        core.order = 1;
        core.lineWidth = 2.0F;
        renderer.drawCircle(NE::Circle{center, BallRadius + 0.5F}, core, NE::ShapeFill::Outline, 24);
        core.color = NE::Color{1.0F, 1.0F, 1.0F, 0.95F};
        core.layer = 7;
        core.order = 2;
        core.lineWidth = 1.0F;
        renderer.drawCircle(NE::Circle{center + NE::Vector2{-2.1F, -2.2F}, 2.2F}, core, NE::ShapeFill::Filled, 12);
    }

    bool waiting = false;
    NE::Vector2 source;
    for (const Ball& ball : balls) {
        if (ball.attached) {
            waiting = true;
            source = ball.position;
            break;
        }
    }
    if (waiting) {
        for (int index = 0; index < 4; ++index) {
            const float distance = 30.0F + static_cast<float>(index) * 17.0F;
            NE::DrawOptions dot;
            dot.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.42F - static_cast<float>(index) * 0.09F};
            dot.layer = 6;
            dot.order = 5;
            renderer.drawCircle(NE::Circle{source + NE::Vector2{0, -distance}, 2.6F}, dot,
                NE::ShapeFill::Filled, 14);
        }
    }
}

void drawBullets(NE::Renderer2D& renderer, const std::vector<Bullet>& bullets)
{
    for (const Bullet& bullet : bullets) {
        NE::DrawOptions glow;
        glow.color = NE::Color{Plum.red, Plum.green, Plum.blue, 0.22F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{bullet.position, 7}, glow, NE::ShapeFill::Filled, 16);
        NE::DrawOptions line;
        line.color = Plum;
        line.layer = 6;
        line.order = 1;
        line.lineWidth = 2;
        renderer.drawLine(bullet.position, bullet.position + NE::Vector2{0, -18}, line);
        line.color = Paper;
        renderer.drawCircle(NE::Circle{bullet.position, 2.6F}, line, NE::ShapeFill::Filled, 12);
    }
}

void drawShield(NE::Renderer2D& renderer, float elapsed)
{
    const float pulse = 0.62F + 0.24F * std::sin(elapsed * 6.0F);
    const float left = InteriorLeft + 8;
    const float right = InteriorRight - 8;
    NE::DrawOptions glow;
    glow.color = NE::Color{Teal.red, Teal.green, Teal.blue, 0.07F + 0.05F * pulse};
    glow.layer = 3;
    glow.order = 0;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 10, right - left, 15}, glow);
    NE::DrawOptions line;
    line.color = NE::Color{0.09F, 0.43F, 0.40F, 0.50F + 0.30F * pulse};
    line.layer = 3;
    line.order = 1;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 4, right - left, 2}, line);
    for (float x = left + 4; x < right; x += 54) {
        line.color = NE::Color{0.36F, 0.72F, 0.58F, 0.38F};
        renderer.drawRectangle(NE::Rect{x, InteriorBottom - 7, 2, 5}, line);
    }
}
}
