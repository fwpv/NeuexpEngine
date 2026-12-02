#pragma once

#include "assets.h"
#include "core/camera.h"
#include "core/math2d.h"
#include "core/resources.h"
#include "entities.h"
#include "graphics/renderer.h"
#include "scene/object_id.h"
#include "scene/scene.h"
#include "sound.h"

#include <random>
#include <unordered_map>
#include <vector>

namespace PlumeSiege
{
enum class MatchPhase
{
    Playing,
    Won,
    Lost
};

// Игровой мир осады: рогатка, 5 птиц (2 вида), разрушаемая конструкция,
// сенсоры границ, разрушение по импульсам столкновений, взрывы и частицы.
class BattleWorld
{
public:
    static constexpr float WorldWidth = 1480.0F;
    static constexpr float WorldHeight = 720.0F;
    static constexpr float MaxPullDistance = 140.0F;
    static constexpr float LaunchVelocityScale = 9.0F;

    bool load(const NeuexpEngine::ResourceFiles& files, const Assets& source,
        NeuexpEngine::ResourceError& error, const std::string& levelPath = "plume_siege/level1.txt");
    bool loadLevel(const NeuexpEngine::ResourceFiles& files, const std::string& levelPath,
        NeuexpEngine::ResourceError& error);
    void reset();
    void update(float deltaTime);

    bool prepareView(int width, int height, NeuexpEngine::CameraError& error);
    void draw(NeuexpEngine::Renderer2D& renderer, const Assets& source) const;

    // Управление вводом в мировых координатах (после cameraView.screenToWorld).
    bool beginPull(NeuexpEngine::Vector2 worldPoint);
    void updatePull(NeuexpEngine::Vector2 worldPoint);
    bool releasePull();
    bool activateFlightAbility();

    // Перетаскивание сцены мышью: захват, сдвиг в экранных пикселях и отпускание.
    void beginPan(NeuexpEngine::Vector2 screenPoint);
    void updatePan(NeuexpEngine::Vector2 screenPoint);
    void endPan();
    bool isPanning() const { return panning; }
    void resetCameraToAuto();

    void adjustZoom(float delta);
    void setShowTrajectory(bool value) { showTrajectory = value; }
    bool isTrajectoryShown() const { return showTrajectory; }
    void setShowDebugPhysics(bool value) { showDebugPhysics = value; }
    bool isDebugPhysicsShown() const { return showDebugPhysics; }

    MatchPhase phase() const { return matchPhase; }
    int score() const { return totalScore; }
    int remainingBirds() const;
    int aliveTargets() const;
    int totalTargets() const { return initialTargets; }
    int activeBlocks() const;
    std::vector<NeuexpEngine::Vector2> aliveTargetPositions() const;
    float destructionPercent() const;
    const BirdObject* currentBird() const;
    bool isPulling() const { return pulling; }
    const NeuexpEngine::CameraView& view() const { return cameraView; }
    const std::vector<Sound>& sounds() const { return soundQueue; }

    // Программный выстрел для автоматических проверок без мыши.
    void launchWithOffset(NeuexpEngine::Vector2 pullOffset);

private:
    void buildScene();
    void destroyEntity(NeuexpEngine::ObjectId id);
    BirdObject* findBird(NeuexpEngine::ObjectId id);
    const BirdObject* findBird(NeuexpEngine::ObjectId id) const;
    BlockObject* findBlock(NeuexpEngine::ObjectId id);
    TargetObject* findTarget(NeuexpEngine::ObjectId id);
    void loadNextBird();
    void processContacts();
    void triggerBlast(NeuexpEngine::Vector2 center, float radius, float impulseStrength);
    void spawnDebris(NeuexpEngine::Vector2 position, NeuexpEngine::Color color, int count);
    void spawnBlastEffects(NeuexpEngine::Vector2 position, NeuexpEngine::Color color);
    void spawnScorePopup(NeuexpEngine::Vector2 position, int value, NeuexpEngine::Color color);
    void updateActiveFlight(float deltaTime);
    void updateParticles(float deltaTime);
    void updateCamera(float deltaTime);
    void evaluateMatchPhase(float deltaTime);

    void drawBackground(NeuexpEngine::Renderer2D& renderer, const Assets& source) const;
    void drawLauncherBack(NeuexpEngine::Renderer2D& renderer, const Assets& source) const;
    void drawLauncherFront(NeuexpEngine::Renderer2D& renderer, const Assets& source) const;
    void drawAimTrajectory(NeuexpEngine::Renderer2D& renderer) const;
    void drawParticlesAndPopups(NeuexpEngine::Renderer2D& renderer) const;
    void drawPhysicsOverlay(NeuexpEngine::Renderer2D& renderer) const;

    Assets assets;
    LevelSpec level;
    NeuexpEngine::Scene scene;
    NeuexpEngine::CameraView cameraView;

    NeuexpEngine::ObjectId groundId = 0;
    NeuexpEngine::ObjectId outSensorLeftId = 0;
    NeuexpEngine::ObjectId outSensorRightId = 0;
    NeuexpEngine::ObjectId outSensorTopId = 0;
    NeuexpEngine::ObjectId activeBirdId = 0;
    std::vector<NeuexpEngine::ObjectId> queuedBirdIds;
    std::unordered_map<NeuexpEngine::ObjectId, BirdObject*> birdsById;
    std::unordered_map<NeuexpEngine::ObjectId, BlockObject*> blocksById;
    std::unordered_map<NeuexpEngine::ObjectId, TargetObject*> targetsById;

    std::vector<NeuexpEngine::Vector2> trailPoints;
    std::vector<Particle> particles;
    std::vector<ScorePopup> popups;
    std::vector<Sound> soundQueue;

    MatchPhase matchPhase = MatchPhase::Playing;
    NeuexpEngine::Vector2 cameraPos{700, 380};
    float cameraZoom = 1.0F;
    float shakeTime = 0;
    float shakeMagnitude = 0;
    bool manualCamera = false;
    bool panning = false;
    NeuexpEngine::Vector2 panLastScreen;

    bool pulling = false;
    NeuexpEngine::Vector2 pullPosition;
    float trailClock = 0;
    float flightClock = 0;
    float endEvaluateClock = 0;
    float endMaxWaitClock = 0;
    float graceClock = 0;
    int totalScore = 0;
    int initialTargets = 0;
    int initialBlocks = 0;
    bool showTrajectory = true;
    bool showDebugPhysics = false;
    std::mt19937 rng{2026};
};
}
