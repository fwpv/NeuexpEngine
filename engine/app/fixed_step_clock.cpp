#include "fixed_step_clock.h"

#include <cassert>

namespace NeuexpEngine
{
FixedStepClock::FixedStepClock(float step, int maxSteps)
    : step(step)
    , maxSteps(maxSteps)
{
    assert(step > 0);
    assert(maxSteps > 0);
}

int FixedStepClock::advance(float deltaTime)
{
    if (!(deltaTime > 0)) {
        return 0;
    }
    accumulator += static_cast<double>(deltaTime);
    const double requested = accumulator / static_cast<double>(step);
    if (requested > static_cast<double>(maxSteps)) {
        accumulator = 0;
        return maxSteps;
    }
    const int steps = static_cast<int>(requested);
    accumulator -= static_cast<double>(steps) * static_cast<double>(step);
    return steps;
}

void FixedStepClock::reset()
{
    accumulator = 0;
}
}
