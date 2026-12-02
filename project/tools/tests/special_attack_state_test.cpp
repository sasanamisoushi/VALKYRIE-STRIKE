#include "Game/Scene/SpecialAttackState.h"
#include <iostream>
#include <stdexcept>

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    SpecialAttackState state;
    Require(state.TryStart(50.0f, 45), "Full gauge must start the attack");
    Require(state.GetGauge() == 50.0f && !state.TryStart(50.0f), "Starting must consume gauge once and block reentry");
    for (int frame = 0; frame < 45; ++frame) {
        Require(state.IsCutIn() && !state.IsFireFrame(6), "No projectile may fire during the cut-in");
        state.Recover(10.0f);
        Require(state.GetGauge() == 50.0f, "Gauge cannot recover during the cut-in");
        Require(!state.Advance(180), "Cut-in must not consume the firing duration");
    }
    Require(!state.IsCutIn() && state.GetFiringFrame() == 0 && state.IsFireFrame(6),
        "The first shot must start immediately after the cut-in");
    int volleys = 0;
    for (int frame = 0; frame < 180; ++frame) {
        if (state.IsFireFrame(6)) ++volleys;
        Require(state.Advance(180) == (frame == 179), "Attack must retain its full firing duration");
    }
    Require(volleys == 30 && !state.IsActive() && !state.IsFireFrame(6), "Cut-in must preserve the original volley count");
    state.Recover(50.0f);
    Require(state.TryStart(50.0f, 3), "Attack must support the edited cut-in duration");
    for (int i = 0; i < 3; ++i) state.Advance(12);
    Require(state.IsFireFrame(6) && state.GetCutInProgress() == 1.0f, "Edited duration must end on the exact frame");
    state.Cancel();
    Require(!state.IsActive() && state.GetGauge() == 50.0f, "Cancel must stop the presentation without refunding gauge");
    state.Reset();
    Require(state.GetGauge() == 100.0f && !state.IsActive(), "Reset must clear the attack and restore gauge");
    std::cout << "Special attack state tests passed\n";
}
