#include "app/fixed_step_clock.h"

#include <iostream>
#include <stdexcept>

namespace
{
using NeuexpEngine::FixedStepClock;

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testAccumulation()
{
    FixedStepClock clock(0.25F, 3);
    require(clock.advance(0.125F) == 0, "A partial step must not run.");
    require(clock.advance(0.125F) == 1, "Accumulated time must produce a step.");
    require(clock.advance(0.5F) == 2, "Whole steps must be returned at once.");
    require(clock.advance(0.5F) == 2, "Remainder must carry into the next call.");
}

void testStepCapDropsDebt()
{
    FixedStepClock clock(0.25F, 3);
    require(clock.advance(10.0F) == 3, "Step count must be limited.");
    require(clock.advance(0.125F) == 0, "Dropped debt must not be simulated later.");
    require(clock.advance(0.125F) == 1, "Clock must resume from the new remainder.");
}

void testReset()
{
    FixedStepClock clock(0.25F, 3);
    require(clock.advance(0.125F) == 0, "Partial step setup failed.");
    clock.reset();
    require(clock.advance(0.125F) == 0, "Reset must forget the accumulator.");
}

void testIgnoredTime()
{
    FixedStepClock clock(0.25F, 3);
    require(clock.advance(0) == 0, "Zero time must not produce steps.");
    require(clock.advance(-1.0F) == 0, "Negative time must not produce steps.");
    require(clock.advance(0.25F) == 1, "Clock must keep working after ignored time.");
}
}

int main()
{
    try {
        testAccumulation();
        testStepCapDropsDebt();
        testReset();
        testIgnoredTime();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
