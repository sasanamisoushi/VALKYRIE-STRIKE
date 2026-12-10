#include "GameCameraManager.h"
#include "Game/Player/Player.h"
#include "engine/Input/Input.h"
#include "engine/Debug/ImGuiManager.h"
#include "externals/json.hpp"
#include <externals/imgui/imgui.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <fstream>

namespace {
	constexpr char kDefaultCameraSettingsPath[] = "resources/camera_settings.json";
	constexpr float kMinFovY = 0.10f;
	constexpr float kMaxFovY = 2.50f;
	constexpr float kMinFarClip = 100.0f;
	constexpr float kMaxFarClip = 50000.0f;
	constexpr float kMinBlend = 0.01f;
	constexpr float kMaxBlend = 1.0f;

	Vector3 SubtractVector3(const Vector3& lhs, const Vector3& rhs) {
		return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
	}

	Vector3 AddVector3(const Vector3& lhs, const Vector3& rhs) {
		return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
	}

	Vector3 ScaleVector3(const Vector3& value, float scale) {
		return { value.x * scale, value.y * scale, value.z * scale };
	}

	Vector3 FlattenYVector3(const Vector3& value) {
		return { value.x, 0.0f, value.z };
	}

	float LengthSqVector3(const Vector3& value) {
		return value.x * value.x + value.y * value.y + value.z * value.z;
	}

	float LengthVector3(const Vector3& value) {
		return std::sqrt(LengthSqVector3(value));
	}

	Vector3 NormalizeOrVector3(const Vector3& value, const Vector3& fallback) {
		const float length = LengthVector3(value);
		if (length <= 0.0001f) {
			return fallback;
		}
		return ScaleVector3(value, 1.0f / length);
	}

	Vector3 LerpVector3(const Vector3& from, const Vector3& to, float t) {
		return {
			from.x + (to.x - from.x) * t,
			from.y + (to.y - from.y) * t,
			from.z + (to.z - from.z) * t
		};
	}

	Quaternion MakeLookQuaternion(const Vector3& forward) {
		const Vector3 normalizedForward = NormalizeOrVector3(forward, { 0.0f, 0.0f, 1.0f });
		const float clampedY = std::clamp(normalizedForward.y, -1.0f, 1.0f);
		const float pitch = -std::asin(clampedY);
		const float yaw = std::atan2(normalizedForward.x, normalizedForward.z);

		Quaternion qPitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, pitch);
		Quaternion qYaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(qYaw, qPitch));
	}
}

GameCameraManager::GameCameraManager() {
}

void GameCameraManager::Initialize() {
	// カメラの初期化
	camera_ = std::make_unique<CG2::Engine::Camera>();

	// デバッグ用カメラの初期化
	debugFlyCamera_ = std::make_unique<CG2::Engine::FlyCamera>();

	// 外部JSONからカメラ調整値を読み込む（失敗時はデフォルト値を維持）
	LoadSettings(kDefaultCameraSettingsPath);
}

void GameCameraManager::SetSettings(const CameraSettings& settings) {
	auto clampFinite = [](float value, float minValue, float maxValue, float fallback) {
		return std::isfinite(value) ? std::clamp(value, minValue, maxValue) : fallback;
	};
	CameraSettings clamped = settings;
	clamped.normalFovY = clampFinite(clamped.normalFovY, kMinFovY, kMaxFovY, CameraSettings{}.normalFovY);
	clamped.normalFarClip = clampFinite(clamped.normalFarClip, kMinFarClip, kMaxFarClip, CameraSettings{}.normalFarClip);
	clamped.cinematicFovY = clampFinite(clamped.cinematicFovY, kMinFovY, kMaxFovY, CameraSettings{}.cinematicFovY);
	clamped.cinematicFarClip = clampFinite(clamped.cinematicFarClip, kMinFarClip, kMaxFarClip, CameraSettings{}.cinematicFarClip);
	clamped.cinematicFocusBlend = clampFinite(clamped.cinematicFocusBlend, kMinBlend, kMaxBlend, CameraSettings{}.cinematicFocusBlend);
	clamped.cinematicDirectionBlend = clampFinite(clamped.cinematicDirectionBlend, kMinBlend, kMaxBlend, CameraSettings{}.cinematicDirectionBlend);
	clamped.cinematicPositionBlend = clampFinite(clamped.cinematicPositionBlend, kMinBlend, kMaxBlend, CameraSettings{}.cinematicPositionBlend);
	clamped.cinematicRotationBlend = clampFinite(clamped.cinematicRotationBlend, kMinBlend, kMaxBlend, CameraSettings{}.cinematicRotationBlend);
	clamped.cinematicBackDistanceMin = clampFinite(clamped.cinematicBackDistanceMin, 1.0f, 500.0f, CameraSettings{}.cinematicBackDistanceMin);
	clamped.cinematicBackDistanceMax = clampFinite(clamped.cinematicBackDistanceMax, clamped.cinematicBackDistanceMin, 500.0f, CameraSettings{}.cinematicBackDistanceMax);
	clamped.cinematicSideOffsetMin = clampFinite(clamped.cinematicSideOffsetMin, 0.0f, 200.0f, CameraSettings{}.cinematicSideOffsetMin);
	clamped.cinematicSideOffsetMax = clampFinite(clamped.cinematicSideOffsetMax, clamped.cinematicSideOffsetMin, 200.0f, CameraSettings{}.cinematicSideOffsetMax);
	clamped.cinematicHeightOffsetMin = clampFinite(clamped.cinematicHeightOffsetMin, 0.0f, 200.0f, CameraSettings{}.cinematicHeightOffsetMin);
	clamped.cinematicHeightOffsetMax = clampFinite(clamped.cinematicHeightOffsetMax, clamped.cinematicHeightOffsetMin, 200.0f, CameraSettings{}.cinematicHeightOffsetMax);
	settings_ = clamped;
}

bool GameCameraManager::LoadSettings(const std::string& filePath) {
	std::ifstream input(filePath);
	if (!input.is_open()) {
		return false;
	}

	try {
		nlohmann::json document;
		input >> document;
		const nlohmann::json& source = document.contains("camera") ? document["camera"] : document;
		CameraSettings loaded = settings_;
		auto readFloat = [&source](const char* key, float& destination) {
			if (source.contains(key) && source[key].is_number()) {
				destination = source[key].get<float>();
			}
		};
		readFloat("normal_fov_y", loaded.normalFovY);
		readFloat("normal_far_clip", loaded.normalFarClip);
		readFloat("cinematic_fov_y", loaded.cinematicFovY);
		readFloat("cinematic_far_clip", loaded.cinematicFarClip);
		readFloat("cinematic_focus_blend", loaded.cinematicFocusBlend);
		readFloat("cinematic_direction_blend", loaded.cinematicDirectionBlend);
		readFloat("cinematic_position_blend", loaded.cinematicPositionBlend);
		readFloat("cinematic_rotation_blend", loaded.cinematicRotationBlend);
		readFloat("cinematic_back_distance_min", loaded.cinematicBackDistanceMin);
		readFloat("cinematic_back_distance_max", loaded.cinematicBackDistanceMax);
		readFloat("cinematic_side_offset_min", loaded.cinematicSideOffsetMin);
		readFloat("cinematic_side_offset_max", loaded.cinematicSideOffsetMax);
		readFloat("cinematic_height_offset_min", loaded.cinematicHeightOffsetMin);
		readFloat("cinematic_height_offset_max", loaded.cinematicHeightOffsetMax);
		SetSettings(loaded);
		return true;
	} catch (const std::exception&) {
		return false;
	}
}

CG2::Engine::Camera* GameCameraManager::GetActiveCamera() const {
	if (isDebugCameraActive_) {
		return static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get());
	}
	return camera_.get();
}

void GameCameraManager::Update(const Enemy* lockedEnemy, const Vector3& playerPosition) {
	if (isDebugCameraActive_) {
		// FlyCameraが自分で入力を消化して自分を更新する
		debugFlyCamera_->Update();
	}
	else {
		bool canUseCinematicCamera =
			isCinematicLockOnCameraEnabled_ &&
			lockedEnemy &&
			!lockedEnemy->IsDead();

		if (canUseCinematicCamera) {
			UpdateCinematicLockOnCamera(camera_.get(), lockedEnemy, playerPosition);
		}
		else {
			UpdateGameplayCamera(playerPosition);
		}
		camera_->Update();
	}
}

void GameCameraManager::UpdateGameplayCamera(const Vector3& playerPosition) {
	if (!camera_) {
		return;
	}

	isCinematicLockOnCameraInitialized_ = false;
	// camera_->SetFovY(settings_.normalFovY); // Let Player handle it
	camera_->SetFarClip(settings_.normalFarClip);

	// 注意：元々はPlayerクラス内でCameraとTargetを同期していたため、
	// 呼び出し元(PlayerのUpdate等)でCameraの位置を更新する必要があります。
}

void GameCameraManager::UpdateCinematicLockOnCamera(CG2::Engine::Camera* targetCamera, const Enemy* lockedEnemy, const Vector3& playerPosition) {
	if (!targetCamera || !lockedEnemy) {
		return;
	}

	const Vector3 enemyPosition = lockedEnemy->GetPosition();
	const float enemyRadius = lockedEnemy->GetCollisionRadius();

	Vector3 playerFocus = playerPosition;
	playerFocus.y += 1.0f;

	Vector3 enemyFocus = enemyPosition;
	enemyFocus.y += enemyRadius * 0.35f;

	Vector3 rawFocus = ScaleVector3(AddVector3(playerFocus, enemyFocus), 0.5f);
	const Vector3 toEnemy = SubtractVector3(enemyFocus, playerFocus);
	const float separation = LengthVector3(toEnemy);
	
	// プレイヤーの向いている方向が必要なため近似（toEnemyをベースに）
	const Vector3 playerForward = NormalizeOrVector3(toEnemy, { 0.0f, 0.0f, 1.0f });
	const Vector3 enemyDirection = NormalizeOrVector3(toEnemy, playerForward);
	const Vector3 flatPlayerForward = NormalizeOrVector3(FlattenYVector3(playerForward), { 0.0f, 0.0f, 1.0f });
	const Vector3 flatEnemyDirection = NormalizeOrVector3(FlattenYVector3(enemyDirection), flatPlayerForward);

	Vector3 rawCameraBackDirection = NormalizeOrVector3(
		AddVector3(
			ScaleVector3(flatPlayerForward, 0.65f),
			ScaleVector3(flatEnemyDirection, 0.35f)),
		flatEnemyDirection);

	const Vector3 worldUp = { 0.0f, 1.0f, 0.0f };
	Vector3 rawSideDirection = CG2::Engine::MyMath::Cross(worldUp, rawCameraBackDirection);
	rawSideDirection = NormalizeOrVector3(rawSideDirection, { 1.0f, 0.0f, 0.0f });

	if (!isCinematicLockOnCameraInitialized_) {
		cinematicLockOnCameraPosition_ = targetCamera->GetTranslate();
		cinematicLockOnCameraRotation_ = MakeLookQuaternion(playerForward);
		cinematicLockOnCameraFocus_ = rawFocus;
		cinematicLockOnCameraBackDirection_ = rawCameraBackDirection;
		cinematicLockOnCameraSeparation_ = separation;
		cinematicLockOnCameraSideSign_ =
			(CG2::Engine::MyMath::Dot(SubtractVector3(targetCamera->GetTranslate(), rawFocus), rawSideDirection) < 0.0f) ? -1.0f : 1.0f;
		isCinematicLockOnCameraInitialized_ = true;
	} else {
		cinematicLockOnCameraFocus_ = LerpVector3(cinematicLockOnCameraFocus_, rawFocus, settings_.cinematicFocusBlend);
		cinematicLockOnCameraBackDirection_ = NormalizeOrVector3(
			LerpVector3(cinematicLockOnCameraBackDirection_, rawCameraBackDirection, settings_.cinematicDirectionBlend),
			rawCameraBackDirection);
		cinematicLockOnCameraSeparation_ += (separation - cinematicLockOnCameraSeparation_) * settings_.cinematicFocusBlend;
	}

	const Vector3 focus = cinematicLockOnCameraFocus_;
	const Vector3 cameraBackDirection = cinematicLockOnCameraBackDirection_;
	const float cameraSeparation = cinematicLockOnCameraSeparation_;
	Vector3 sideDirection = CG2::Engine::MyMath::Cross(worldUp, cameraBackDirection);
	sideDirection = NormalizeOrVector3(sideDirection, rawSideDirection);
	sideDirection = ScaleVector3(sideDirection, cinematicLockOnCameraSideSign_);

	const int32_t clientWidth = CG2::Engine::WinApp::GetClientWidth();
	const int32_t clientHeight = CG2::Engine::WinApp::GetClientHeight();
	const float aspectRatio = (clientWidth > 0 && clientHeight > 0)
		? static_cast<float>(clientWidth) / static_cast<float>(clientHeight)
		: 16.0f / 9.0f;
	const float horizontalFov = 2.0f * std::atan(std::tan(settings_.cinematicFovY * 0.5f) * aspectRatio);
	const float fitDistance = (cameraSeparation * 0.55f + 4.0f) / std::tan(horizontalFov * 0.5f);
	const float distanceBase = 16.0f + cameraSeparation * 0.45f;
	const float fitBackDistance = fitDistance + 8.0f;
	const float desiredBackDistance = (distanceBase > fitBackDistance) ? distanceBase : fitBackDistance;
	const float backDistance = std::clamp(desiredBackDistance, settings_.cinematicBackDistanceMin, settings_.cinematicBackDistanceMax);
	const float sideOffset = std::clamp(cameraSeparation * 0.22f, settings_.cinematicSideOffsetMin, settings_.cinematicSideOffsetMax);
	const float heightOffset = std::clamp(4.0f + cameraSeparation * 0.18f, settings_.cinematicHeightOffsetMin, settings_.cinematicHeightOffsetMax);

	Vector3 desiredPosition = focus;
	desiredPosition = AddVector3(desiredPosition, ScaleVector3(cameraBackDirection, -backDistance));
	desiredPosition = AddVector3(desiredPosition, ScaleVector3(sideDirection, sideOffset));
	desiredPosition.y += heightOffset;

	Vector3 lookTarget = focus;
	lookTarget.y += std::clamp(cameraSeparation * 0.04f, 0.5f, 2.5f);
	const Vector3 lookForward = NormalizeOrVector3(SubtractVector3(lookTarget, desiredPosition), cameraBackDirection);
	const Quaternion desiredRotation = MakeLookQuaternion(lookForward);

	cinematicLockOnCameraPosition_ = LerpVector3(cinematicLockOnCameraPosition_, desiredPosition, settings_.cinematicPositionBlend);
	cinematicLockOnCameraRotation_ = CG2::Engine::MyMath::Slerp(cinematicLockOnCameraRotation_, desiredRotation, settings_.cinematicRotationBlend);

	targetCamera->SetFovY(settings_.cinematicFovY);
	targetCamera->SetFarClip(settings_.cinematicFarClip);
	targetCamera->SetTranslate(cinematicLockOnCameraPosition_);
	targetCamera->SetQuaternion(cinematicLockOnCameraRotation_);
}

