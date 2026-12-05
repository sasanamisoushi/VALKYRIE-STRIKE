#include "Game/Player/BoostState.h"
#include <iostream>
#include <stdexcept>

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    BoostState state;
    Require(state.GetHeatRatio() == 0.0f && !state.IsOverheated(), "Start empty and usable");
    for (int frame = 0; frame < 120; ++frame) state.Update(true);
    Require(state.IsBoosting() && state.GetHeatRatio() == 0.5f, "Two seconds reaches half heat");
    for (int frame = 0; frame < 45; ++frame) state.Update(false);
    Require(!state.IsBoosting() && state.GetHeatRatio() == 0.25f, "Releasing boost cools partial heat");
    state.Update(true);
    Require(state.IsBoosting(), "Partial cooling must allow boost immediately");
    state.Reset();
    for (int frame = 0; frame < 240; ++frame) state.Update(true);
    Require(state.IsOverheated() && !state.IsBoosting() && state.GetHeatRatio() == 1.0f,
        "Four seconds must fill and disable boost");
    for (int frame = 0; frame < 179; ++frame) {
        // 押し続けても、離しても、変形で要求が消えても過熱ロックは0まで継続する。
        state.Update(frame % 2 == 0);
        Require(state.IsOverheated() && !state.IsBoosting(), "Cannot restart before fully cooled");
    }
    state.Update(true);
    Require(!state.IsOverheated() && state.GetHeatRatio() == 0.0f && !state.IsBoosting(),
        "Three seconds must reach exactly zero, even while held");
    state.Update(true);
    Require(state.IsBoosting() && state.GetHeatRatio() > 0.0f, "Held boost resumes after full cooling");
    state.Reset();
    for (int frame = 0; frame < 1000; ++frame) state.Update(false);
    Require(state.GetHeatRatio() == 0.0f && !state.IsBoosting(), "Idle heat must never go negative");
    for (int frame = 0; frame < 240; ++frame) state.Update(true);
    state.Reset();
    Require(!state.IsOverheated() && state.GetHeatRatio() == 0.0f, "Restart resets overheat");
    std::cout << "Boost state tests passed\n";
}
