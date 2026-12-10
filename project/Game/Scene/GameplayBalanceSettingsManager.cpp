#include <cmath>
#include "GameplayBalanceSettingsManager.h"
#include "Game/enemy/JammerEnemy.h"

#include "externals/json.hpp"

#include <algorithm>
#include <exception>
#include <fstream>

using json = nlohmann::json;

void GameplayBalanceSettingsManager::CaptureDefaults(Player* player) {
	if (!player) {
		return;
	}
	for (int mode = 0; mode < 3; ++mode) {
		settings_.playerModes[mode] = player->GetModeParams(static_cast<PlayerMode>(mode));
	}
	settings_.transformPhysics = player->GetTransformPhysicsParams();
	settings_.playerMaxHP = player->GetMaxHP();
	settings_.fighterCameraMode = static_cast<int>(player->GetFighterCameraMode());
	settings_.fighterMouseMode = static_cast<int>(player->GetFighterMouseMode());
	settings_.fighterVirtualStickDeadzone = player->GetFighterVirtualStickDeadzone();
	settings_.fighterVirtualStickTurnMultiplier = player->GetFighterVirtualStickTurnMultiplier();
}

void GameplayBalanceSettingsManager::Set(
	const GameplayBalanceSettings& settings,
	Player* player,
	GameplayBalanceMissileSettings* missileSettings) {
	settings_ = settings;
	Apply(player, missileSettings);
}

void GameplayBalanceSettingsManager::ClampMissileSettings(GameplayBalanceMissileSettings& missileSettings) {
	const GameplayBalanceMissileSettings defaults{};
	if (!std::isfinite(missileSettings.normalSpeed)) missileSettings.normalSpeed = defaults.normalSpeed;
	if (!std::isfinite(missileSettings.normalHomingStrength)) missileSettings.normalHomingStrength = defaults.normalHomingStrength;
	if (!std::isfinite(missileSettings.normalScale)) missileSettings.normalScale = defaults.normalScale;
	if (!std::isfinite(missileSettings.normalCollisionRadius)) missileSettings.normalCollisionRadius = defaults.normalCollisionRadius;
	if (!std::isfinite(missileSettings.homingSpeed)) missileSettings.homingSpeed = defaults.homingSpeed;
	if (!std::isfinite(missileSettings.homingStrength)) missileSettings.homingStrength = defaults.homingStrength;
	if (!std::isfinite(missileSettings.homingScale)) missileSettings.homingScale = defaults.homingScale;
	if (!std::isfinite(missileSettings.homingCollisionRadius)) missileSettings.homingCollisionRadius = defaults.homingCollisionRadius;
	if (!std::isfinite(missileSettings.homingTrailWidth)) missileSettings.homingTrailWidth = defaults.homingTrailWidth;
	if (!std::isfinite(missileSettings.muzzleOffset)) missileSettings.muzzleOffset = defaults.muzzleOffset;

	missileSettings.normalSpeed = std::clamp(missileSettings.normalSpeed, 0.01f, 10.0f);
	missileSettings.normalHomingStrength = std::clamp(missileSettings.normalHomingStrength, 0.0f, 1.0f);
	missileSettings.normalScale = std::clamp(missileSettings.normalScale, 0.01f, 5.0f);
	missileSettings.normalCollisionRadius = std::clamp(missileSettings.normalCollisionRadius, 0.01f, 10.0f);
	missileSettings.normalLifeTime = std::clamp(missileSettings.normalLifeTime, 1, 3600);
	missileSettings.homingSpeed = std::clamp(missileSettings.homingSpeed, 0.01f, 10.0f);
	missileSettings.homingStrength = std::clamp(missileSettings.homingStrength, 0.0f, 1.0f);
	missileSettings.homingScale = std::clamp(missileSettings.homingScale, 0.01f, 5.0f);
	missileSettings.homingCollisionRadius = std::clamp(missileSettings.homingCollisionRadius, 0.01f, 10.0f);
	missileSettings.homingTrailWidth = std::clamp(missileSettings.homingTrailWidth, 0.0f, 10.0f);
	missileSettings.homingLifeTime = std::clamp(missileSettings.homingLifeTime, 1, 3600);
	missileSettings.muzzleOffset = std::clamp(missileSettings.muzzleOffset, 0.0f, 20.0f);
}

void GameplayBalanceSettingsManager::Apply(
	Player* player,
	GameplayBalanceMissileSettings* missileSettings) {
	settings_.playerMaxHP = std::clamp(settings_.playerMaxHP, 1, 1000);
	settings_.fighterCameraMode = std::clamp(settings_.fighterCameraMode, 0, 1);
	settings_.fighterMouseMode = std::clamp(settings_.fighterMouseMode, 0, 1);
	if (!std::isfinite(settings_.fighterVirtualStickDeadzone)) settings_.fighterVirtualStickDeadzone = 0.15f;
	if (!std::isfinite(settings_.fighterVirtualStickTurnMultiplier)) settings_.fighterVirtualStickTurnMultiplier = 2.0f;
	settings_.fighterVirtualStickDeadzone = std::clamp(settings_.fighterVirtualStickDeadzone, 0.0f, 0.45f);
	settings_.fighterVirtualStickTurnMultiplier = std::clamp(settings_.fighterVirtualStickTurnMultiplier, 0.5f, 4.0f);
	settings_.specialAttackCost = std::clamp(settings_.specialAttackCost, 0.0f, 100.0f);
	settings_.spGaugeRecoveryPerSecond = std::clamp(settings_.spGaugeRecoveryPerSecond, 0.0f, 60.0f);
	settings_.specialAttackDurationFrames = std::clamp(settings_.specialAttackDurationFrames, 1, 3600);
	settings_.specialAttackCutInFrames = std::clamp(settings_.specialAttackCutInFrames, 1, 180);
	settings_.specialAttackFireIntervalFrames = std::clamp(settings_.specialAttackFireIntervalFrames, 1, 300);
	settings_.songDurationFrames = std::clamp(settings_.songDurationFrames, 60, 7200);
	settings_.bossMaxActiveMinions = std::clamp(settings_.bossMaxActiveMinions, 0, 24);
	settings_.jammerFieldRadius = std::clamp(settings_.jammerFieldRadius, 5.0f, 300.0f);
	JammerEnemy::SetFieldRadius(settings_.jammerFieldRadius);
	settings_.jammerChargeRadius = std::clamp(settings_.jammerChargeRadius, 0.1f, settings_.jammerFieldRadius);
	if (!std::isfinite(settings_.fighterCursorWidthRatio)) settings_.fighterCursorWidthRatio = 0.5f;
	if (!std::isfinite(settings_.fighterCursorHeightRatio)) settings_.fighterCursorHeightRatio = 0.5f;
	settings_.fighterCursorWidthRatio = std::clamp(settings_.fighterCursorWidthRatio, 0.1f, 1.0f);
	settings_.fighterCursorHeightRatio = std::clamp(settings_.fighterCursorHeightRatio, 0.1f, 1.0f);
	settings_.playerNormalBulletDamage = std::clamp(settings_.playerNormalBulletDamage, 0, 100);
	settings_.playerHomingBulletDamage = std::clamp(settings_.playerHomingBulletDamage, 0, 100);
	settings_.enemyNormalBulletDamage = std::clamp(settings_.enemyNormalBulletDamage, 0, 100);
	settings_.enemyHomingBulletDamage = std::clamp(settings_.enemyHomingBulletDamage, 0, 100);
	settings_.enemyGroundBeamDamage = std::clamp(settings_.enemyGroundBeamDamage, 0, 100);
	settings_.enemyHeavyCannonDamage = std::clamp(settings_.enemyHeavyCannonDamage, 0, 100);
	settings_.enemyBossGroundBeamDamage = std::clamp(settings_.enemyBossGroundBeamDamage, 0, 100);
	settings_.enemyBossBeamDamage = std::clamp(settings_.enemyBossBeamDamage, 0, 100);
	JammerEnemy::SetChargeRadius(settings_.jammerChargeRadius);
	settings_.speedRushMaxAltitude = std::clamp(settings_.speedRushMaxAltitude, 1.0f, 200.0f);
	settings_.speedRushMinSpeedRatio = std::clamp(settings_.speedRushMinSpeedRatio, 0.05f, 2.0f);
	settings_.speedRushMaxParticlesPerFrame = std::clamp(settings_.speedRushMaxParticlesPerFrame, 1, 16);
	settings_.speedRushSpawnDistance = std::clamp(settings_.speedRushSpawnDistance, 1.0f, 50.0f);
	settings_.speedRushSpawnHalfWidth = std::clamp(settings_.speedRushSpawnHalfWidth, 0.1f, 30.0f);
	settings_.speedRushSpawnHalfHeight = std::clamp(settings_.speedRushSpawnHalfHeight, 0.1f, 20.0f);
	settings_.speedRushParticleSpeed = std::clamp(settings_.speedRushParticleSpeed, 0.01f, 3.0f);
	settings_.speedRushParticleScale = std::clamp(settings_.speedRushParticleScale, 0.01f, 3.0f);
	settings_.speedRushParticleLifetime = std::clamp(settings_.speedRushParticleLifetime, 0.05f, 2.0f);
	settings_.lowAltitudeDustMaxGroundDistance = std::clamp(settings_.lowAltitudeDustMaxGroundDistance, 0.1f, 100.0f);
	settings_.lowAltitudeDustMinIntensity = std::clamp(settings_.lowAltitudeDustMinIntensity, 0.01f, 1.0f);
	settings_.lowAltitudeDustEmissionMultiplier = std::clamp(settings_.lowAltitudeDustEmissionMultiplier, 0.1f, 4.0f);
	settings_.lowAltitudeDustScaleMultiplier = std::clamp(settings_.lowAltitudeDustScaleMultiplier, 0.1f, 4.0f);
	settings_.lowAltitudeDustLifetimeMultiplier = std::clamp(settings_.lowAltitudeDustLifetimeMultiplier, 0.1f, 4.0f);
	settings_.lowAltitudeDustOpacityMultiplier = std::clamp(settings_.lowAltitudeDustOpacityMultiplier, 0.1f, 2.0f);

	if (missileSettings) {
		ClampMissileSettings(*missileSettings);
	}
	if (player) {
		player->SetMaxHP(settings_.playerMaxHP);
		player->SetFighterCameraMode(static_cast<Player::FighterCameraMode>(settings_.fighterCameraMode));
		player->SetFighterMouseMode(static_cast<Player::FighterMouseMode>(settings_.fighterMouseMode));
		player->SetFighterVirtualStickDeadzone(settings_.fighterVirtualStickDeadzone);
		player->SetFighterVirtualStickTurnMultiplier(settings_.fighterVirtualStickTurnMultiplier);
		for (int mode = 0; mode < 3; ++mode) {
			player->SetModeParams(static_cast<PlayerMode>(mode), settings_.playerModes[mode]);
			settings_.playerModes[mode] = player->GetModeParams(static_cast<PlayerMode>(mode));
		}
		player->SetTransformPhysicsParams(settings_.transformPhysics);
		settings_.transformPhysics = player->GetTransformPhysicsParams();
	}
}

bool GameplayBalanceSettingsManager::Load(
	const std::string& filePath,
	Player* player,
	GameplayBalanceMissileSettings* missileSettings) {
	std::ifstream input(filePath);
	if (!input.is_open()) {
		return false;
	}

	try {
		json root;
		input >> root;
		const json& source = root.contains("gameplay_balance") ? root["gameplay_balance"] : root;
		GameplayBalanceSettings loaded = settings_;
		auto readFloat = [&source](const char* name, float& value) {
			if (source.contains(name) && source[name].is_number()) {
				value = source[name].get<float>();
			}
		};
		auto readInt = [&source](const char* name, int& value) {
			if (source.contains(name) && source[name].is_number_integer()) {
				value = source[name].get<int>();
			}
		};

		readFloat("special_attack_cost", loaded.specialAttackCost);
		readFloat("sp_recovery_per_second", loaded.spGaugeRecoveryPerSecond);
		readInt("special_attack_duration_frames", loaded.specialAttackDurationFrames);
		readInt("special_attack_cutin_frames", loaded.specialAttackCutInFrames);
		readInt("special_attack_fire_interval_frames", loaded.specialAttackFireIntervalFrames);
		readInt("song_duration_frames", loaded.songDurationFrames);
		readInt("boss_max_active_minions", loaded.bossMaxActiveMinions);
		readFloat("jammer_field_radius", loaded.jammerFieldRadius);
		readFloat("jammer_charge_radius", loaded.jammerChargeRadius);
		readFloat("fighter_cursor_width_ratio", loaded.fighterCursorWidthRatio);
		readFloat("fighter_cursor_height_ratio", loaded.fighterCursorHeightRatio);
		readInt("fighter_camera_mode", loaded.fighterCameraMode);
		readInt("fighter_mouse_mode", loaded.fighterMouseMode);
		readFloat("fighter_virtual_stick_deadzone", loaded.fighterVirtualStickDeadzone);
		readFloat("fighter_virtual_stick_turn_multiplier", loaded.fighterVirtualStickTurnMultiplier);
		readInt("player_max_hp", loaded.playerMaxHP);
		readInt("player_normal_bullet_damage", loaded.playerNormalBulletDamage);
		readInt("player_homing_bullet_damage", loaded.playerHomingBulletDamage);
		readInt("enemy_normal_bullet_damage", loaded.enemyNormalBulletDamage);
		readInt("enemy_homing_bullet_damage", loaded.enemyHomingBulletDamage);
		readInt("enemy_ground_beam_damage", loaded.enemyGroundBeamDamage);
		readInt("enemy_heavy_cannon_damage", loaded.enemyHeavyCannonDamage);
		readInt("enemy_boss_ground_beam_damage", loaded.enemyBossGroundBeamDamage);
		readInt("enemy_boss_beam_damage", loaded.enemyBossBeamDamage);
		if (source.contains("speed_rush_enabled") && source["speed_rush_enabled"].is_boolean()) {
			loaded.speedRushEnabled = source["speed_rush_enabled"].get<bool>();
		}
		readFloat("speed_rush_max_altitude", loaded.speedRushMaxAltitude);
		readFloat("speed_rush_min_speed_ratio", loaded.speedRushMinSpeedRatio);
		readInt("speed_rush_max_particles_per_frame", loaded.speedRushMaxParticlesPerFrame);
		readFloat("speed_rush_spawn_distance", loaded.speedRushSpawnDistance);
		readFloat("speed_rush_spawn_half_width", loaded.speedRushSpawnHalfWidth);
		readFloat("speed_rush_spawn_half_height", loaded.speedRushSpawnHalfHeight);
		readFloat("speed_rush_particle_speed", loaded.speedRushParticleSpeed);
		readFloat("speed_rush_particle_scale", loaded.speedRushParticleScale);
		readFloat("speed_rush_particle_lifetime", loaded.speedRushParticleLifetime);
		if (source.contains("low_altitude_dust_enabled") && source["low_altitude_dust_enabled"].is_boolean()) {
			loaded.lowAltitudeDustEnabled = source["low_altitude_dust_enabled"].get<bool>();
		}
		readFloat("low_altitude_dust_max_ground_distance", loaded.lowAltitudeDustMaxGroundDistance);
		readFloat("low_altitude_dust_min_intensity", loaded.lowAltitudeDustMinIntensity);
		readFloat("low_altitude_dust_emission_multiplier", loaded.lowAltitudeDustEmissionMultiplier);
		readFloat("low_altitude_dust_scale_multiplier", loaded.lowAltitudeDustScaleMultiplier);
		readFloat("low_altitude_dust_lifetime_multiplier", loaded.lowAltitudeDustLifetimeMultiplier);
		readFloat("low_altitude_dust_opacity_multiplier", loaded.lowAltitudeDustOpacityMultiplier);
		if (source.contains("transform_physics") && source["transform_physics"].is_object()) {
			const json& transform = source["transform_physics"];
			auto getTransformFloat = [&transform](const char* name, float& value) {
				if (transform.contains(name) && transform[name].is_number()) value = transform[name].get<float>();
			};
			getTransformFloat("fg_brake_duration", loaded.transformPhysics.fgBrakeDuration);
			getTransformFloat("fg_brake_damping", loaded.transformPhysics.fgBrakeDamping);
			getTransformFloat("fg_turn_boost_mult", loaded.transformPhysics.fgTurnBoostMult);
			getTransformFloat("gf_boost_duration", loaded.transformPhysics.gfBoostDuration);
			getTransformFloat("gf_charge_duration", loaded.transformPhysics.gfChargeDuration);
			getTransformFloat("camera_blend_duration", loaded.transformPhysics.cameraBlendDuration);
			getTransformFloat("gf_camera_fov_degrees", loaded.transformPhysics.gfCameraFovDegrees);
			getTransformFloat("gf_camera_extra_back", loaded.transformPhysics.gfCameraExtraBack);
			getTransformFloat("gf_camera_follow_speed", loaded.transformPhysics.gfCameraFollowSpeed);
			getTransformFloat("gf_initial_speed_mul", loaded.transformPhysics.gfInitialSpeedMul);
			getTransformFloat("gf_homing_cut_time", loaded.transformPhysics.gfHomingCutTime);
			getTransformFloat("transform_cooldown", loaded.transformPhysics.transformCooldown);
		}

		if (missileSettings) {
			readFloat("normal_speed", missileSettings->normalSpeed);
			readFloat("normal_homing_strength", missileSettings->normalHomingStrength);
			readFloat("normal_scale", missileSettings->normalScale);
			readFloat("normal_collision_radius", missileSettings->normalCollisionRadius);
			readInt("normal_lifetime", missileSettings->normalLifeTime);
			readFloat("homing_speed", missileSettings->homingSpeed);
			readFloat("homing_strength", missileSettings->homingStrength);
			readFloat("homing_scale", missileSettings->homingScale);
			readFloat("homing_collision_radius", missileSettings->homingCollisionRadius);
			readFloat("homing_trail_width", missileSettings->homingTrailWidth);
			readInt("homing_lifetime", missileSettings->homingLifeTime);
			readFloat("muzzle_offset", missileSettings->muzzleOffset);
		}

		if (source.contains("player_modes") && source["player_modes"].is_array()) {
			for (size_t mode = 0; mode < 3 && mode < source["player_modes"].size(); ++mode) {
				const json& p = source["player_modes"][mode];
				if (!p.is_object()) {
					continue;
				}
				auto& target = loaded.playerModes[mode];
				auto getFloat = [&p](const char* name, float& value) {
					if (p.contains(name) && p[name].is_number()) {
						value = p[name].get<float>();
					}
				};
				getFloat("max_speed", target.maxMoveSpeed);
				getFloat("acceleration", target.moveAcceleration);
				getFloat("damping", target.moveDamping);
				getFloat("pitch_speed", target.pitchSpeed);
				getFloat("yaw_speed", target.yawSpeed);
				getFloat("roll_speed", target.rollSpeed);
				getFloat("lock_angle_dot", target.lockOnAngleDot);
				getFloat("lock_distance", target.maxLockOnDistance);
				getFloat("normal_damage_multiplier", target.normalDamageMultiplier);
				getFloat("normal_fire_rate_multiplier", target.normalFireRateMultiplier);
				getFloat("multi_lock_acquire_rate_multiplier", target.multiLockAcquireRateMultiplier);
				getFloat("missile_reload_rate_multiplier", target.missileReloadRateMultiplier);
				if (p.contains("max_multi_lock") && p["max_multi_lock"].is_number_integer()) {
					target.maxMultiLock = p["max_multi_lock"].get<int>();
				}
				if (p.contains("can_guard") && p["can_guard"].is_boolean()) {
					target.canGuard = p["can_guard"].get<bool>();
				}
				if (p.contains("can_melee") && p["can_melee"].is_boolean()) {
					target.canMelee = p["can_melee"].get<bool>();
				}
			}
		}

		Set(loaded, player, missileSettings);
		return true;
	} catch (const std::exception&) {
		return false;
	}
}

bool GameplayBalanceSettingsManager::Save(
	const std::string& filePath,
	const GameplayBalanceMissileSettings* missileSettings) const {
	std::ofstream output(filePath, std::ios::trunc);
	if (!output.is_open()) {
		return false;
	}

	const GameplayBalanceMissileSettings missiles = missileSettings ? *missileSettings : GameplayBalanceMissileSettings{};
	json modes = json::array();
	for (const PlayerModeParams& p : settings_.playerModes) {
		modes.push_back({
			{ "max_speed", p.maxMoveSpeed },
			{ "acceleration", p.moveAcceleration },
			{ "damping", p.moveDamping },
			{ "pitch_speed", p.pitchSpeed },
			{ "yaw_speed", p.yawSpeed },
			{ "roll_speed", p.rollSpeed },
			{ "can_guard", p.canGuard },
			{ "can_melee", p.canMelee },
			{ "max_multi_lock", p.maxMultiLock },
			{ "normal_damage_multiplier", p.normalDamageMultiplier },
			{ "normal_fire_rate_multiplier", p.normalFireRateMultiplier },
			{ "multi_lock_acquire_rate_multiplier", p.multiLockAcquireRateMultiplier },
			{ "missile_reload_rate_multiplier", p.missileReloadRateMultiplier },
			{ "lock_angle_dot", p.lockOnAngleDot },
			{ "lock_distance", p.maxLockOnDistance },
		});
	}

	const json root = {
		{ "gameplay_balance", {
			{ "special_attack_cost", settings_.specialAttackCost },
			{ "sp_recovery_per_second", settings_.spGaugeRecoveryPerSecond },
			{ "special_attack_duration_frames", settings_.specialAttackDurationFrames },
			{ "special_attack_cutin_frames", settings_.specialAttackCutInFrames },
			{ "special_attack_fire_interval_frames", settings_.specialAttackFireIntervalFrames },
			{ "song_duration_frames", settings_.songDurationFrames },
			{ "boss_max_active_minions", settings_.bossMaxActiveMinions },
			{ "jammer_field_radius", settings_.jammerFieldRadius },
			{ "jammer_charge_radius", settings_.jammerChargeRadius },
			{ "fighter_cursor_width_ratio", settings_.fighterCursorWidthRatio },
			{ "fighter_cursor_height_ratio", settings_.fighterCursorHeightRatio },
			{ "fighter_camera_mode", settings_.fighterCameraMode },
			{ "fighter_mouse_mode", settings_.fighterMouseMode },
			{ "fighter_virtual_stick_deadzone", settings_.fighterVirtualStickDeadzone },
			{ "fighter_virtual_stick_turn_multiplier", settings_.fighterVirtualStickTurnMultiplier },
			{ "player_max_hp", settings_.playerMaxHP },
			{ "player_normal_bullet_damage", settings_.playerNormalBulletDamage },
			{ "player_homing_bullet_damage", settings_.playerHomingBulletDamage },
			{ "enemy_normal_bullet_damage", settings_.enemyNormalBulletDamage },
			{ "enemy_homing_bullet_damage", settings_.enemyHomingBulletDamage },
			{ "enemy_ground_beam_damage", settings_.enemyGroundBeamDamage },
			{ "enemy_heavy_cannon_damage", settings_.enemyHeavyCannonDamage },
			{ "enemy_boss_ground_beam_damage", settings_.enemyBossGroundBeamDamage },
			{ "enemy_boss_beam_damage", settings_.enemyBossBeamDamage },
			{ "speed_rush_enabled", settings_.speedRushEnabled },
			{ "speed_rush_max_altitude", settings_.speedRushMaxAltitude },
			{ "speed_rush_min_speed_ratio", settings_.speedRushMinSpeedRatio },
			{ "speed_rush_max_particles_per_frame", settings_.speedRushMaxParticlesPerFrame },
			{ "speed_rush_spawn_distance", settings_.speedRushSpawnDistance },
			{ "speed_rush_spawn_half_width", settings_.speedRushSpawnHalfWidth },
			{ "speed_rush_spawn_half_height", settings_.speedRushSpawnHalfHeight },
			{ "speed_rush_particle_speed", settings_.speedRushParticleSpeed },
			{ "speed_rush_particle_scale", settings_.speedRushParticleScale },
			{ "speed_rush_particle_lifetime", settings_.speedRushParticleLifetime },
			{ "low_altitude_dust_enabled", settings_.lowAltitudeDustEnabled },
			{ "low_altitude_dust_max_ground_distance", settings_.lowAltitudeDustMaxGroundDistance },
			{ "low_altitude_dust_min_intensity", settings_.lowAltitudeDustMinIntensity },
			{ "low_altitude_dust_emission_multiplier", settings_.lowAltitudeDustEmissionMultiplier },
			{ "low_altitude_dust_scale_multiplier", settings_.lowAltitudeDustScaleMultiplier },
			{ "low_altitude_dust_lifetime_multiplier", settings_.lowAltitudeDustLifetimeMultiplier },
			{ "low_altitude_dust_opacity_multiplier", settings_.lowAltitudeDustOpacityMultiplier },
			{ "normal_speed", missiles.normalSpeed },
			{ "normal_homing_strength", missiles.normalHomingStrength },
			{ "normal_scale", missiles.normalScale },
			{ "normal_collision_radius", missiles.normalCollisionRadius },
			{ "normal_lifetime", missiles.normalLifeTime },
			{ "homing_speed", missiles.homingSpeed },
			{ "homing_strength", missiles.homingStrength },
			{ "homing_scale", missiles.homingScale },
			{ "homing_collision_radius", missiles.homingCollisionRadius },
			{ "homing_trail_width", missiles.homingTrailWidth },
			{ "homing_lifetime", missiles.homingLifeTime },
			{ "muzzle_offset", missiles.muzzleOffset },
			{ "transform_physics", {
				{ "fg_brake_duration", settings_.transformPhysics.fgBrakeDuration },
				{ "fg_brake_damping", settings_.transformPhysics.fgBrakeDamping },
				{ "fg_turn_boost_mult", settings_.transformPhysics.fgTurnBoostMult },
				{ "gf_boost_duration", settings_.transformPhysics.gfBoostDuration },
				{ "gf_charge_duration", settings_.transformPhysics.gfChargeDuration },
				{ "camera_blend_duration", settings_.transformPhysics.cameraBlendDuration },
				{ "gf_camera_fov_degrees", settings_.transformPhysics.gfCameraFovDegrees },
				{ "gf_camera_extra_back", settings_.transformPhysics.gfCameraExtraBack },
				{ "gf_camera_follow_speed", settings_.transformPhysics.gfCameraFollowSpeed },
				{ "gf_initial_speed_mul", settings_.transformPhysics.gfInitialSpeedMul },
				{ "gf_homing_cut_time", settings_.transformPhysics.gfHomingCutTime },
				{ "transform_cooldown", settings_.transformPhysics.transformCooldown },
			} },
			{ "player_modes", modes },
		} }
	};
	output << root.dump(2) << '\n';
	return output.good();
}
