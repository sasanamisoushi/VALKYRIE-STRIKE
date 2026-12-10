#include "engine/Utility/ObjectView.h"
#include "PlayerFlightEffectController.h"

#include "DamageFeedbackState.h"
#include "GameplayBalanceSettingsManager.h"
#include "SongFlightTrailRenderer.h"
#include "SongState.h"
#include "WarpExitPresentationState.h"
#include "Game/Player/Player.h"
#include "Game/obstacle/Obstacle.h"
#include "engine/Camera/Camera.h"
#include "engine/Graphics/PostEffect.h"
#include "engine/Input/Input.h"
#include "engine/Particle/ParticleManager.h"
#include "engine/math/MyMath.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr char kSpeedRushParticleGroup[] = "lowAltitudeSpeedRush";
constexpr char kDownwashParticleGroup[] = "lowAltitudeDownwash";
constexpr char kDustTrailParticleGroup[] = "lowAltitudeDustTrail";
constexpr char kDustDebrisParticleGroup[] = "lowAltitudeDustDebris";
constexpr float kPi = 3.14159265f;

float RandomRange(float minVal, float maxVal) {
	static std::mt19937 engine(std::random_device{}());
	std::uniform_real_distribution<float> dist(minVal, maxVal);
	return dist(engine);
}

Vector3 AddVector3(const Vector3& lhs, const Vector3& rhs) {
	return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

Vector3 ScaleVector3(const Vector3& v, float scale) {
	return { v.x * scale, v.y * scale, v.z * scale };
}

Vector3 NormalizeOrVector3(const Vector3& v, const Vector3& fallback) {
	const float len = CG2::Engine::MyMath::Length(v);
	if (len <= 0.0001f) {
		return fallback;
	}
	return { v.x / len, v.y / len, v.z / len };
}

bool GetTriangleY(const Vector3& p0, const Vector3& p1, const Vector3& p2, float x, float z, float& outY) {
	const float denominator = (p1.z - p2.z) * (p0.x - p2.x) + (p2.x - p1.x) * (p0.z - p2.z);
	if (std::abs(denominator) < 0.00001f) {
		return false;
	}
	const float w0 = ((p1.z - p2.z) * (x - p2.x) + (p2.x - p1.x) * (z - p2.z)) / denominator;
	const float w1 = ((p2.z - p0.z) * (x - p2.x) + (p0.x - p2.x) * (z - p2.z)) / denominator;
	const float w2 = 1.0f - w0 - w1;
	if (w0 < -0.01f || w1 < -0.01f || w2 < -0.01f) {
		return false;
	}
	outY = w0 * p0.y + w1 * p1.y + w2 * p2.y;
	return true;
}

bool SampleGroundBelow(CG2::Engine::ObjectView<const Obstacle> obstacles, const Vector3& playerPosition,
	float& outGroundY) {
	Sphere probe{};
	probe.center = playerPosition;
	probe.radius = 1.5f;
	bool foundGround = false;
	float highestGround = -100000.0f;
	for (const Obstacle* obstacle : obstacles) {
		if (!obstacle || obstacle->IsStageBounds() || !obstacle->IsCollisionEnabled() || !obstacle->IsUseMeshCollider()) {
			continue;
		}
		const std::vector<Triangle>& triangles = obstacle->GetWorldTriangles();
		for (const size_t triangleIndex : obstacle->GetNearbyWorldTriangleIndices(probe)) {
			const Triangle& triangle = triangles[triangleIndex];
			if (std::abs(triangle.normal.y) < 0.15f) {
				continue;
			}
			float groundY = 0.0f;
			if (GetTriangleY(triangle.p[0], triangle.p[1], triangle.p[2], playerPosition.x, playerPosition.z, groundY) &&
				groundY <= playerPosition.y + 0.1f && groundY > highestGround) {
				highestGround = groundY;
				foundGround = true;
			}
		}
	}
	if (foundGround) {
		outGroundY = highestGround;
	}
	return foundGround;
}
} // namespace

void PlayerFlightEffectController::UpdatePostEffect(const Player* player, DamageFeedbackState& damageFeedbackState) const {
	if (!CG2::Engine::PostEffect::GetInstance()) {
		return;
	}

	bool isBoosting = false;
	if (player && player->GetCurrentMode() == PlayerMode::Fighter) {
		const float maxSpeed = player->GetModeParams(PlayerMode::Fighter).maxMoveSpeed;
		const float speed = CG2::Engine::MyMath::Length(player->GetVelocity());
		if (speed > maxSpeed * 1.5f) {
			isBoosting = true;
			const float effectProgress = std::clamp((speed - maxSpeed * 1.5f) / (maxSpeed * 3.0f - maxSpeed * 1.5f), 0.0f, 1.0f);
			const float vignetteRadius = 0.5f - 0.1f * effectProgress;
			// 加速中は爆発・トレイルと重なりやすいため、軽量なビネットだけを使う。
			CG2::Engine::PostEffect::GetInstance()->SetVignette(vignetteRadius, 0.4f);
		}
	}

	if (player) {
		damageFeedbackState.ObservePlayerHP(player->GetHP());
	}

	if (damageFeedbackState.ConsumeEffectFrame()) {
		CG2::Engine::PostEffect::GetInstance()->SetEffectType(13); // Fold Wave
	} else if (!isBoosting) {
		CG2::Engine::PostEffect::GetInstance()->SetEffectType(0); // 0: Normal
	}
}

void PlayerFlightEffectController::EmitLowAltitudeSpeedRush(const PlayerFlightEffectContext& context) {
	// 巡航は数本、加速初動は短時間だけ密度を上げる。秒間レートで生成し、
	// フレームごとの切り上げによって常時60本/秒以上になることを防ぐ。
	if (!context.shouldUpdateGame || context.isGameOverActive || context.isTitleBackgroundMode ||
		!context.player || !context.activeCamera || !context.particleManager || !context.balanceSettings) {
		return;
	}
	const auto resetRush = [&]() {
		speedRushBoostBlend_ = 0.0f;
		speedRushEmissionRemainder_ = 0.0f;
		speedRushSurgeRemaining_ = 0.0f;
		wasSpeedRushBoosting_ = false;
		context.particleManager->ClearParticleGroup(kSpeedRushParticleGroup);
	};
	if (context.gameplayElapsedFrames < lastSpeedRushFrame_) resetRush();
	lastSpeedRushFrame_ = context.gameplayElapsedFrames;

	const GameplayBalanceSettings& rush = *context.balanceSettings;
	if (!rush.speedRushEnabled || context.player->GetCurrentMode() != PlayerMode::Fighter ||
		context.player->IsDead() || context.player->IsSpecialAttackActive()) {
		// ガウォークでは残存粒子も即座に消して、停止中の気流を残さない。
		resetRush();
		return;
	}

	const float fighterMaxSpeed = (std::max)(0.01f, context.player->GetModeParams(PlayerMode::Fighter).maxMoveSpeed);
	const float speedRatio = CG2::Engine::MyMath::Length(context.player->GetVelocity()) / fighterMaxSpeed;
	const bool isFighter = context.player->GetCurrentMode() == PlayerMode::Fighter;
	const bool manualBoost = context.player->IsBoosting() && speedRatio > 1.0f;
	const bool isBoosting = isFighter && !context.player->IsDead() && !context.player->IsSpecialAttackActive() &&
		(context.player->IsTransformBoostActive() || manualBoost);
	constexpr float kDeltaTime = 1.0f / 60.0f;
	if (isBoosting && !wasSpeedRushBoosting_) {
		speedRushSurgeRemaining_ = 0.50f;
		speedRushEmissionRemainder_ += 15.0f; // 初動だけ先行発生。1フレーム上限内で放出する。
	}
	wasSpeedRushBoosting_ = isBoosting;
	speedRushSurgeRemaining_ = (std::max)(0.0f, speedRushSurgeRemaining_ - kDeltaTime);
	const float boostTarget = isBoosting ? 1.0f : 0.0f;
	// 立ち上がり約0.08秒、解除後は0.4秒かけて巡航へ戻す。停止中は進めない。
	const float blendStep = 1.0f / (60.0f * (isBoosting ? 0.08f : 0.40f));
	speedRushBoostBlend_ += std::clamp(boostTarget - speedRushBoostBlend_, -blendStep, blendStep);
	if (!isFighter || context.player->IsDead() || context.player->IsSpecialAttackActive()) return;
	const float boost = speedRushBoostBlend_;
	const float altitudeFactor = std::clamp(1.0f - context.player->GetPosition().y / rush.speedRushMaxAltitude, 0.0f, 1.0f);
	const float speedRange = (std::max)(0.05f, 1.20f - rush.speedRushMinSpeedRatio);
	const float speedFactor = std::clamp((speedRatio - rush.speedRushMinSpeedRatio) / speedRange, 0.0f, 1.0f);
	// 巡航は従来の低空条件を維持。ブースト時だけ高度に関係なく気流を補う。
	const float intensity = (std::max)(altitudeFactor * speedFactor, boost * speedFactor * 0.65f);
	if (intensity <= 0.01f) {
		speedRushEmissionRemainder_ = 0.0f;
		return;
	}
	// 実際の巡航は maxMoveSpeed * 0.8。半分未満では生成しない。
	const float cruiseSpeedRatio = 0.8f;
	if (speedRatio < cruiseSpeedRatio * 0.5f) {
		speedRushEmissionRemainder_ = 0.0f;
		context.particleManager->ClearParticleGroup(kSpeedRushParticleGroup);
		return;
	}
	const float surge = std::clamp(speedRushSurgeRemaining_ / 0.10f, 0.0f, 1.0f);
	const float densityBoost = boost * (0.35f + 0.65f * surge);
	const float cruiseCount = 3.0f + 3.0f * speedFactor;
	const float targetCount = cruiseCount + (20.0f - cruiseCount) * densityBoost;
	const float particleLifetime = rush.speedRushParticleLifetime + (0.20f - rush.speedRushParticleLifetime) * boost;
	// 寿命が短い分だけ発生を増やす。同時生存数は巡航6本、加速25本を上限にする。
	const float spawnRate = targetCount / (std::max)(0.05f, particleLifetime);
	speedRushEmissionRemainder_ += spawnRate * kDeltaTime;
	const int liveCount = static_cast<int>(context.particleManager->GetParticleCount(kSpeedRushParticleGroup));
	const int limit = boost > 0.01f ? 25 : 6;
	const int desiredCount = (std::min)(limit, static_cast<int>(std::ceil(targetCount)));
	const int available = (std::max)(0, desiredCount - liveCount);
	const int particleCount = (std::min)({static_cast<int>(speedRushEmissionRemainder_), available,
		(std::max)(1, rush.speedRushMaxParticlesPerFrame)});
	speedRushEmissionRemainder_ -= static_cast<float>(particleCount);
	if (available == 0) speedRushEmissionRemainder_ = (std::min)(speedRushEmissionRemainder_, 1.0f);

	const Matrix4x4& cameraWorld = context.activeCamera->GetWorldMatrix();
	const Vector3 forward = { cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2] };
	const Vector3 right = { cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2] };
	const Vector3 up = { cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2] };
	const Vector3 backward = ScaleVector3(NormalizeOrVector3(context.player->GetVelocity(), forward), -1.0f);
	const float frameSeed = static_cast<float>(context.gameplayElapsedFrames);
	for (int index = 0; index < particleCount; ++index) {
		const float seed = frameSeed * 1.731f + static_cast<float>(index) * 13.217f;
		const float sideSeed = std::sin(seed * 2.13f);
		const float heightSeed = std::sin(seed * 5.71f + 0.8f);
		float side = sideSeed * rush.speedRushSpawnHalfWidth;
		float height = heightSeed * rush.speedRushSpawnHalfHeight;
		const float depth = rush.speedRushSpawnDistance + std::sin(seed * 3.47f) * 1.8f;
		if (boost > 0.0f) {
			// 現在のFOV・画面比率に合わせた四隅～外周へ寄せ、照準付近を空ける。
			const Matrix4x4& projection = context.activeCamera->GetProjectionMatrix();
			const float halfWidth = (std::max)(0.1f, depth) / (std::max)(0.001f, projection.m[0][0]);
			const float halfHeight = (std::max)(0.1f, depth) / (std::max)(0.001f, projection.m[1][1]);
			const float radius = (std::max)(0.001f, (std::max)(std::abs(sideSeed), std::abs(heightSeed)));
			const float edge = 0.68f + 0.20f * std::abs(std::sin(seed * 0.73f));
			side += (sideSeed / radius * edge * halfWidth - side) * boost;
			height += (heightSeed / radius * edge * halfHeight - height) * boost;
		}
		const Vector3 spawnPosition = AddVector3(context.activeCamera->GetTranslate(), AddVector3(
			ScaleVector3(forward, depth), AddVector3(ScaleVector3(right, side), ScaleVector3(up, height))));
		CG2::Engine::ParticleManager::CustomParticleParams streak{};
		streak.position = spawnPosition;
		streak.velocity = ScaleVector3(backward, rush.speedRushParticleSpeed * (0.75f + intensity * 0.55f) * (1.0f + 0.45f * boost));
		streak.color = { 0.80f - 0.08f * boost, 0.88f + 0.10f * boost, 1.0f,
			std::clamp((0.20f + intensity * 0.30f) * (1.0f + 0.35f * boost) * RandomRange(0.75f, 1.25f), 0.0f, 1.0f) };
		streak.initialScale = rush.speedRushParticleScale * (0.8f + 0.2f * std::abs(std::sin(seed)));
		streak.finalScale = streak.initialScale * 0.65f;
		streak.aspectScale = { 0.08f * RandomRange(0.8f, 1.2f),
			4.0f * (1.0f + 0.8f * boost) * RandomRange(0.75f, 1.25f) };
		streak.alignToVelocity = true;
		streak.cameraFadeDistance = 3.0f;
		streak.lifeTime = (std::max)(0.05f, particleLifetime + RandomRange(-0.05f, 0.05f) * boost);
		context.particleManager->EmitCustom(kSpeedRushParticleGroup, streak);
	}
}

void PlayerFlightEffectController::EmitLowAltitudeDownwash(const PlayerFlightEffectContext& context) const {
	if (!context.shouldUpdateGame || context.isGameOverActive || context.isTitleBackgroundMode ||
		!context.player || !context.particleManager || !context.obstacles || !context.balanceSettings) {
		return;
	}
	const GameplayBalanceSettings& dust = *context.balanceSettings;
	if (!dust.lowAltitudeDustEnabled) {
		return;
	}

	float groundY = 0.0f;
	const Vector3 playerPosition = context.player->GetPosition();
	if (!SampleGroundBelow(context.obstacles, playerPosition, groundY)) {
		return;
	}
	const float groundDistance = playerPosition.y - groundY;
	if (groundDistance < 0.0f || groundDistance > dust.lowAltitudeDustMaxGroundDistance) {
		return;
	}

	const float playerSpeed = CG2::Engine::MyMath::Length(context.player->GetVelocity());
	const float maxSpeed = (std::max)(0.01f, context.player->GetModeParams(context.player->GetCurrentMode()).maxMoveSpeed);
	const float rawSpeedRatio = playerSpeed / maxSpeed;
	const float speedFactor = std::clamp(rawSpeedRatio, 0.0f, 1.0f);
	const float boostFactor = std::clamp(rawSpeedRatio, 0.0f, 2.5f);
	const float heightFactor = 1.0f - groundDistance / dust.lowAltitudeDustMaxGroundDistance;
	const float intensity = speedFactor * heightFactor;
	if (intensity < dust.lowAltitudeDustMinIntensity) {
		return;
	}

	const OBB playerObb = context.player->GetOBB();
	const Vector3 forward = NormalizeOrVector3(
		{ playerObb.orientations[2].x, 0.0f, playerObb.orientations[2].z }, { 0.0f, 0.0f, 1.0f });
	const Vector3 backDir = { -forward.x, 0.0f, -forward.z };
	const Vector3 rightDir = { forward.z, 0.0f, -forward.x };
	// 常に機体ではなく、真下に投影した地面を発生源にする。
	const Vector3 groundHitPos = { playerPosition.x, groundY + 0.10f, playerPosition.z };
	const bool isHighSpeedFlight =
		(context.player->GetCurrentMode() == PlayerMode::Fighter && rawSpeedRatio >= 0.40f) ||
		rawSpeedRatio >= 0.75f;

	if (!isHighSpeedFlight) {
		// ホバー／低速時：地面に張り付いたドーナツ状のダウンウォッシュ。
		if (context.gameplayElapsedFrames % 5 != 0) {
			return;
		}
		const Vector4 dustColor = { 0.56f, 0.45f, 0.29f,
			std::clamp((0.18f + intensity * 0.30f) * dust.lowAltitudeDustOpacityMultiplier, 0.0f, 1.0f) };
		constexpr int kRingDirectionCount = 8;
		constexpr float kTwoPi = 6.28318530f;
		for (int index = 0; index < kRingDirectionCount; ++index) {
			const float angle = kTwoPi * static_cast<float>(index) / static_cast<float>(kRingDirectionCount) +
				static_cast<float>(context.gameplayElapsedFrames) * 0.035f;
			const Vector3 outward = { std::cos(angle), 0.10f, std::sin(angle) };
			context.particleManager->EmitDirectionalBurst(kDownwashParticleGroup, groundHitPos, outward, 1,
				dustColor, 0.18f, 0.30f + intensity * 0.26f, 0.08f,
				(0.40f + intensity * 0.26f) * dust.lowAltitudeDustScaleMultiplier, 0.10f,
				0.45f * dust.lowAltitudeDustLifetimeMultiplier, 0.76f * dust.lowAltitudeDustLifetimeMultiplier, 0.22f);
		}
		return;
	}

	// =========================================================================
	// ポッドレース風「超高速・低空砂煙」の3層構造
	// =========================================================================

	// ① 【核心】超高速で「後方＋横（ハの字）」へ吹き飛ぶ激しい土埃（ジェット風圧）
	const int jetDustCount = std::clamp(
		static_cast<int>(std::round((1.5f + boostFactor * 2.2f) * (0.45f + heightFactor * 0.55f) * dust.lowAltitudeDustEmissionMultiplier)),
		1, 16);
	for (int i = 0; i < jetDustCount; ++i) {
		// 左右のハの字に勢いよく逃がす方向ベクトル
		const float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
		const float sideFactor = sideSign * RandomRange(0.55f, 1.65f);
		const Vector3 pushDir = NormalizeOrVector3(
			AddVector3(ScaleVector3(backDir, 2.0f), ScaleVector3(rightDir, sideFactor)),
			backDir);

		const float finalSpeed = (playerSpeed * 0.85f + RandomRange(0.24f, 0.54f)) * (0.65f + heightFactor * 0.45f);
		const float startScale = RandomRange(0.55f, 1.05f) * (0.65f + heightFactor * 0.50f) * dust.lowAltitudeDustScaleMultiplier;
		const float tone = RandomRange(0.90f, 1.12f);

		CG2::Engine::ParticleManager::CustomParticleParams params{};
		params.position = AddVector3(groundHitPos, AddVector3(
			ScaleVector3(rightDir, sideSign * RandomRange(0.4f, 1.4f)),
			ScaleVector3(backDir, RandomRange(0.0f, 0.9f))));
		params.velocity = {
			pushDir.x * finalSpeed,
			RandomRange(0.012f, 0.055f), // 上へは少しだけ跳ね上げる
			pushDir.z * finalSpeed,
		};
		params.color = {
			std::clamp(0.62f * tone, 0.0f, 1.0f),
			std::clamp(0.50f * tone, 0.0f, 1.0f),
			std::clamp(0.34f * tone, 0.0f, 1.0f),
			std::clamp((0.20f + intensity * 0.24f) * RandomRange(0.8f, 1.15f) * dust.lowAltitudeDustOpacityMultiplier, 0.08f, 0.48f),
		};
		params.initialScale = startScale;
		params.finalScale = startScale * RandomRange(2.4f, 3.8f);
		params.lifeTime = RandomRange(0.40f, 0.80f) * dust.lowAltitudeDustLifetimeMultiplier;
		params.velocityDrag = 0.045f;
		params.upwardAcceleration = 0.0007f;
		params.initialRotation = RandomRange(-kPi, kPi);
		params.angularVelocity = RandomRange(-0.08f, 0.08f);
		context.particleManager->EmitCustom(kDownwashParticleGroup, params);
	}

	// ② 後方にずっと残る、巨大で不規則な「モクモクした砂煙の帯（軌跡）」
	const int trailDustCount = std::clamp(
		static_cast<int>(std::round((1.2f + boostFactor * 1.4f) * (0.45f + heightFactor * 0.55f) * dust.lowAltitudeDustEmissionMultiplier)),
		1, 12);
	for (int i = 0; i < trailDustCount; ++i) {
		const float startScale = RandomRange(0.85f, 1.45f) * (0.70f + heightFactor * 0.40f) * dust.lowAltitudeDustScaleMultiplier;
		const float tone = RandomRange(0.88f, 1.10f);
		const float lateralOffset = RandomRange(-1.4f, 1.4f);

		CG2::Engine::ParticleManager::CustomParticleParams params{};
		params.position = AddVector3(groundHitPos, AddVector3(
			ScaleVector3(backDir, RandomRange(0.8f, 2.3f)),
			ScaleVector3(rightDir, lateralOffset)));
		params.position.y += RandomRange(0.05f, 0.35f);
		params.velocity = {
			backDir.x * (playerSpeed * 0.18f + RandomRange(0.02f, 0.07f)) + rightDir.x * RandomRange(-0.06f, 0.06f),
			RandomRange(0.015f, 0.042f), // ゆっくりフワフワ立ち上る
			backDir.z * (playerSpeed * 0.18f + RandomRange(0.02f, 0.07f)) + rightDir.z * RandomRange(-0.06f, 0.06f),
		};
		// 薄いアルファ（0.10〜0.20）で多数重ねて巨大なモヤの帯を作る
		params.color = {
			std::clamp(0.68f * tone, 0.0f, 1.0f),
			std::clamp(0.56f * tone, 0.0f, 1.0f),
			std::clamp(0.40f * tone, 0.0f, 1.0f),
			std::clamp(RandomRange(0.10f, 0.19f) * (0.60f + heightFactor * 0.40f) * dust.lowAltitudeDustOpacityMultiplier, 0.0f, 1.0f),
		};
		params.initialScale = startScale;
		// 1.5〜3.0秒かけて元の10倍前後まで急膨張させる
		params.finalScale = startScale * RandomRange(8.5f, 12.0f);
		params.lifeTime = RandomRange(1.50f, 3.00f) * dust.lowAltitudeDustLifetimeMultiplier;
		params.velocityDrag = 0.032f;
		params.upwardAcceleration = 0.00045f;
		params.initialRotation = RandomRange(-kPi, kPi);
		params.angularVelocity = RandomRange(-0.024f, 0.024f);
		context.particleManager->EmitCustom(kDustTrailParticleGroup, params);
	}

	// ③ 飛び散る「目に見える砂礫（デブリ）・小石」
	const int debrisCount = std::clamp(
		static_cast<int>(std::round((1.5f + boostFactor * 2.0f) * (0.45f + heightFactor * 0.55f) * dust.lowAltitudeDustEmissionMultiplier)),
		1, 16);
	for (int i = 0; i < debrisCount; ++i) {
		const float sideFactor = RandomRange(-1.85f, 1.85f);
		const Vector3 scatterDir = NormalizeOrVector3(
			AddVector3(ScaleVector3(backDir, RandomRange(0.9f, 1.9f)), ScaleVector3(rightDir, sideFactor)),
			backDir);
		const float horizontalSpeed = (playerSpeed * 0.90f + RandomRange(0.18f, 0.48f)) * (0.65f + heightFactor * 0.45f);
		const float pebbleScale = RandomRange(0.055f, 0.145f) * dust.lowAltitudeDustScaleMultiplier;
		const float tone = RandomRange(0.75f, 1.15f);

		CG2::Engine::ParticleManager::CustomParticleParams params{};
		params.position = AddVector3(groundHitPos, AddVector3(
			ScaleVector3(rightDir, RandomRange(-1.3f, 1.3f)),
			ScaleVector3(backDir, RandomRange(-0.2f, 0.8f))));
		params.velocity = {
			scatterDir.x * horizontalSpeed,
			RandomRange(0.10f, 0.28f), // 勢いよく跳ね上げて放物線を描く
			scatterDir.z * horizontalSpeed,
		};
		params.color = {
			std::clamp(0.42f * tone, 0.0f, 1.0f),
			std::clamp(0.34f * tone, 0.0f, 1.0f),
			std::clamp(0.23f * tone, 0.0f, 1.0f),
			std::clamp(RandomRange(0.78f, 0.95f) * dust.lowAltitudeDustOpacityMultiplier, 0.0f, 1.0f),
		};
		params.initialScale = pebbleScale;
		params.finalScale = pebbleScale * 0.65f;
		params.lifeTime = RandomRange(0.45f, 0.95f) * dust.lowAltitudeDustLifetimeMultiplier;
		params.velocityDrag = 0.010f;
		// 強めの重力で放物線を描いて落下させる
		params.upwardAcceleration = -0.014f;
		params.initialRotation = RandomRange(-kPi, kPi);
		params.angularVelocity = RandomRange(-0.28f, 0.28f);
		context.particleManager->EmitCustom(kDustDebrisParticleGroup, params);
	}
}

void PlayerFlightEffectController::UpdateAfterPlayerMovement(const PlayerFlightEffectContext& context) {
	EmitLowAltitudeSpeedRush(context);
	EmitLowAltitudeDownwash(context);

	// プレイヤーの移動・加速処理が完了した後の座標を履歴に入れる。
	// これにより、高速移動時にも残像リボンの先端が機体から離れない。
	if (context.songState && context.songState->IsActive() && context.shouldUpdateGame &&
		context.player && context.songFlightTrailRenderer) {
		context.songFlightTrailRenderer->Update(*context.player);
	}

	if (context.warpExitPresentation) {
		context.warpExitPresentation->UpdateGate(context.activeCamera);
	}
}
