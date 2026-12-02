#include "Game/combat/JammingState.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    JammingWeaponState weapon;
    for (int i = 0; i < 600; ++i) weapon.Advance(false);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Cooldown && weapon.GetRadius() == 0,
        "Enemy outside trigger distance must never deploy");
    weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Charging && weapon.GetRadius() == 0,
        "Charge warning must not jam the player");
    for (int i = 0; i < JammingWeaponState::kChargeFrames; ++i) weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Active, "Charge must transition to active field");
    Require(weapon.GetRadius() > 0 && weapon.GetRadius() < JammingWeaponState::kRadius,
        "Field must expand from the enemy, not instantly cover full radius");
    for (int i = 0; i < JammingWeaponState::kExpansionFrames; ++i) weapon.Advance(true);
    Require(std::abs(weapon.GetRadius() - JammingWeaponState::kRadius) < 0.001f, "Field must reach full radius");
    Require(std::abs(weapon.GetRadius(24.0f) - 24.0f) < 0.001f, "Live radius changes must affect the active field");
    Require(weapon.GetRadius(0.0f) == 5.0f && weapon.GetRadius(999.0f) == 300.0f,
        "Radius must stay within the editable bounds");
    for (int i = JammingWeaponState::kExpansionFrames; i < JammingWeaponState::kActiveFrames; ++i) weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Cooldown && weapon.GetRadius() == 0,
        "Field must cease after its active duration");
    for (int i = 0; i < JammingWeaponState::kCooldownFrames - 1; ++i) weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Cooldown, "Weapon must respect cooldown");
    weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Charging, "Enemy must be able to deploy again");

    JammingStatus player;
    player.Apply();
    for (int i = 0; i < 120; ++i) player.Advance();
    Require(player.IsActive() && player.GetRemainingFrames() == 60,
        "Jamming must persist after leaving the field or destroying the source");
    player.Apply();
    Require(player.GetRemainingFrames() == JammingStatus::kDurationFrames,
        "Another exposure must refresh, not stack, the duration");
    for (int i = 0; i < JammingStatus::kDurationFrames; ++i) player.Advance();
    Require(!player.IsActive(), "Jamming must expire without further exposure");
    player.Apply();
    player.Reset();
    Require(!player.IsActive(), "Respawn must remove residual jamming");
    weapon.Reset();
    for (int i = 0; i < JammingWeaponState::kInitialDelayFrames - 1; ++i) weapon.Advance(true);
    Require(weapon.GetRadius() == 0 && weapon.GetPhase() == JammingWeaponState::Phase::Cooldown,
        "Spawn must have an initial safe window");
    weapon.BeginCharge();
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Charging && weapon.GetRadius(40.0f) == 0,
        "Manual test firing must still start with a harmless warning");
    weapon.PreviewFullField();
    Require(weapon.GetRadius(40.0f) == 40.0f, "Paused preview must show the configured full radius");
    Require(weapon.GetChargeRadius(8.0f, 9.4f) == 0.0f, "Warning must only appear while charging");
    weapon.BeginCharge();
    float previousRadius = 0.0f;
    for (int i = 0; i < JammingWeaponState::kChargeFrames; ++i) {
        const float radius = weapon.GetChargeRadius(12.0f, 9.4f);
        Require(radius >= previousRadius && radius <= 9.4f, "Warning must grow without exceeding the small field");
        previousRadius = radius;
        weapon.Advance(true);
    }
    weapon.PreviewCharge();
    Require(std::abs(weapon.GetChargeRadius(8.0f, 9.4f) - 8.0f) < 0.001f,
        "Paused warning preview must show its configured maximum");
    Require(std::abs(weapon.GetChargeRadius(12.0f, 5.0f) - 5.0f) < 0.001f,
        "Shrinking the field must immediately limit the warning");
    Require(std::abs(weapon.GetChargeRadius(2.0f, 9.4f) - 2.0f) < 0.001f,
        "Editing the warning must update the preview independently of the field");
    weapon.Advance(true);
    Require(weapon.GetPhase() == JammingWeaponState::Phase::Active && weapon.GetChargeRadius(8.0f, 9.4f) == 0.0f,
        "Resuming the warning preview must proceed to the active field");
    std::cout << "Jamming state tests passed\n";
}
