#pragma once

#include "arena_objects.h"
#include "graphics/renderer.h"

#include <vector>

namespace Vitrage
{
void drawFieldFrame(NeuexpEngine::Renderer2D& renderer);
void drawBalls(NeuexpEngine::Renderer2D& renderer, const std::vector<Ball>& balls);
void drawBullets(NeuexpEngine::Renderer2D& renderer, const std::vector<Bullet>& bullets);
void drawShield(NeuexpEngine::Renderer2D& renderer, float elapsed);
}
