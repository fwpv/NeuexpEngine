#include "effects.h"
#include "core/geometry.h"
#include "core/transform.h"
#include "field.h"
#include "graphics/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr std::size_t MaximumParticles = 700;

NE::Color lighten(NE::Color color, float amount)
{
    color.red += (1.0F - color.red) * amount;
    color.green += (1.0F - color.green) * amount;
    color.blue += (1.0F - color.blue) * amount;
    return color;
}
}

void Effects::reset(std::uint32_t seed)
{
    rng.seed(seed);
    particles.clear();
    shockwaves.clear();
    popups.clear();
}

float Effects::randomUnit()
{
    return unit(rng);
}

void Effects::addParticle(const Particle& particle)
{
    particles.push_back(particle);
    if (particles.size() > MaximumParticles) {
        particles.erase(particles.begin(), particles.begin() + 100);
    }
}

void Effects::addShockwave(NE::Vector2 center, float startRadius, float maximumRadius, float life,
    NE::Color color)
{
    shockwaves.push_back(Shockwave{center, startRadius, startRadius, maximumRadius, life, life, color});
    if (shockwaves.size() > 24) {
        shockwaves.erase(shockwaves.begin());
    }
}

void Effects::spawnBlockBurst(NE::Vector2 position, NE::Color color)
{
    addShockwave(position, 8, 36, 0.26F, color);
    for (int index = 0; index < 12; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 60.0F + randomUnit() * 260.0F;
        Particle particle;
        particle.position = position + NE::Vector2{(randomUnit() - 0.5F) * BlockWidth,
            (randomUnit() - 0.5F) * BlockHeight};
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = index % 3 == 0 ? lighten(color, 0.55F) : color;
        particle.maximumLife = 0.32F + randomUnit() * 0.42F;
        particle.life = particle.maximumLife;
        particle.size = 2.0F + randomUnit() * 3.5F;
        particle.gravity = 300;
        particle.drag = 2.6F;
        particle.rectangle = index % 2 == 0;
        particle.rotation = randomUnit() * NE::Pi * 2.0F;
        particle.angularVelocity = (randomUnit() - 0.5F) * 9.0F;
        addParticle(particle);
    }
}

void Effects::spawnExplosionBurst(NE::Vector2 position)
{
    const NE::Color fire{0.86F, 0.30F, 0.16F, 1};
    addShockwave(position, 14, ExplosionRadius, 0.38F, fire);
    addShockwave(position, 6, ExplosionRadius * 0.62F, 0.30F, NE::Color{0.95F, 0.72F, 0.25F, 1});
    for (int index = 0; index < 30; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 110.0F + randomUnit() * 390.0F;
        Particle particle;
        particle.position = position + NE::Vector2{(randomUnit() - 0.5F) * 34, (randomUnit() - 0.5F) * 26};
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = index % 4 == 0 ? NE::Color{1.0F, 0.86F, 0.58F, 1} : fire;
        particle.maximumLife = 0.35F + randomUnit() * 0.55F;
        particle.life = particle.maximumLife;
        particle.size = 2.2F + randomUnit() * 4.8F;
        particle.gravity = 210;
        particle.drag = 2.0F;
        particle.rectangle = index % 3 == 0;
        particle.rotation = randomUnit() * NE::Pi * 2.0F;
        particle.angularVelocity = (randomUnit() - 0.5F) * 12.0F;
        addParticle(particle);
    }
}

void Effects::spawnSparks(NE::Vector2 position, NE::Color color, int count)
{
    for (int index = 0; index < count; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 40.0F + randomUnit() * 150.0F;
        Particle particle;
        particle.position = position;
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = lighten(color, 0.35F);
        particle.maximumLife = 0.16F + randomUnit() * 0.22F;
        particle.life = particle.maximumLife;
        particle.size = 1.4F + randomUnit() * 1.8F;
        particle.gravity = 60;
        particle.drag = 4.0F;
        addParticle(particle);
    }
}

void Effects::addPopup(NE::Vector2 position, int points, NE::Color tint)
{
    Popup popup;
    popup.position = position + NE::Vector2{0, -6};
    popup.text = "+" + std::to_string(points);
    popup.color = tint.red > tint.blue ? NE::Color{0.70F, 0.22F, 0.10F, 1}
        : NE::Color{0.07F, 0.42F, 0.42F, 1};
    popup.maximumLife = 0.85F;
    popup.life = popup.maximumLife;
    popups.push_back(popup);
    if (popups.size() > 40) {
        popups.erase(popups.begin());
    }
}

void Effects::update(float deltaTime)
{
    for (Particle& particle : particles) {
        particle.life -= deltaTime;
        particle.velocity.y += particle.gravity * deltaTime;
        particle.velocity *= 1.0F / (1.0F + particle.drag * deltaTime);
        particle.position += particle.velocity * deltaTime;
        particle.rotation += particle.angularVelocity * deltaTime;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& particle) { return particle.life <= 0; }), particles.end());

    for (Shockwave& wave : shockwaves) {
        wave.life -= deltaTime;
        const float progress = 1.0F - std::clamp(wave.life / wave.maximumLife, 0.0F, 1.0F);
        wave.radius = wave.startRadius + (wave.maximumRadius - wave.startRadius) * progress;
    }
    shockwaves.erase(std::remove_if(shockwaves.begin(), shockwaves.end(),
        [](const Shockwave& wave) { return wave.life <= 0; }), shockwaves.end());

    for (Popup& popup : popups) {
        popup.life -= deltaTime;
        popup.position.y -= 34.0F * deltaTime;
    }
    popups.erase(std::remove_if(popups.begin(), popups.end(),
        [](const Popup& popup) { return popup.life <= 0; }), popups.end());
}

void Effects::draw(NE::Renderer2D& renderer) const
{
    for (const Shockwave& wave : shockwaves) {
        const float alpha = std::clamp(wave.life / wave.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = NE::Color{wave.color.red, wave.color.green, wave.color.blue, alpha * 0.62F};
        options.layer = 8;
        options.order = 0;
        options.lineWidth = 2;
        renderer.drawCircle(NE::Circle{wave.center, wave.radius}, options, NE::ShapeFill::Outline, 36);
    }
    for (const Particle& particle : particles) {
        const float alpha = std::clamp(particle.life / particle.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = particle.color;
        options.color.alpha *= alpha;
        options.layer = 8;
        options.order = alpha;
        if (particle.rectangle) {
            NE::Transform2 transform;
            transform.position = particle.position;
            transform.rotation = particle.rotation;
            options.transform = transform.toAffine();
            const float half = particle.size * (0.45F + 0.55F * alpha);
            renderer.drawRectangle(NE::Rect{-half, -half, half * 2, half * 2}, options);
        } else {
            renderer.drawCircle(NE::Circle{particle.position, particle.size * (0.35F + 0.65F * alpha)},
                options, NE::ShapeFill::Filled, 12);
        }
    }
    for (const Popup& popup : popups) {
        const float alpha = std::clamp(popup.life / popup.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = popup.color;
        options.color.alpha *= alpha;
        options.layer = 9;
        renderer.drawDebugText(popup.text, popup.position, options, 1.5F, NE::TextAlignment::Center);
    }
}
}
