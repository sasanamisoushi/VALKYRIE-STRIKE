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
    std::cout << "Jamming state tests passed\n";
}
