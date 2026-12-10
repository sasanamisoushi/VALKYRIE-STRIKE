#pragma once

#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "Game/enemy/Enemy.h"
#include <memory>
#include <string>

// カメラ関連の処理を管理するクラス (GameCameraManager)
class GameCameraManager {
public:
	struct CameraSettings {
		float normalFovY = 0.45f;
		float normalFarClip = 3000.0f;
		float cinematicFovY = 0.70f;
		float cinematicFarClip = 3000.0f;
		float cinematicFocusBlend = 0.18f;
		float cinematicDirectionBlend = 0.10f;
		float cinematicPositionBlend = 0.10f;
		float cinematicRotationBlend = 0.12f;
		float cinematicBackDistanceMin = 16.0f;
		float cinematicBackDistanceMax = 75.0f;
		float cinematicSideOffsetMin = 2.0f;
		float cinematicSideOffsetMax = 10.0f;
		float cinematicHeightOffsetMin = 5.0f;
		float cinematicHeightOffsetMax = 16.0f;
	};

	GameCameraManager();
	~GameCameraManager() = default;

	// 初期化
	void Initialize();

	// 外部JSONからカメラ調整値を読み込む（失敗時はデフォルト値を維持）
	bool LoadSettings(const std::string& filePath = "resources/camera_settings.json");
	const CameraSettings& GetSettings() const { return settings_; }
	void SetSettings(const CameraSettings& settings);

	// 毎フレームの更新処理
	void Update(const Enemy* lockedEnemy, const Vector3& playerPosition);

	// デバッグカメラの有効・無効を切り替える
	void SetDebugCameraActive(bool isActive) { isDebugCameraActive_ = isActive; }
	bool IsDebugCameraActive() const { return isDebugCameraActive_; }

	void SetEditorPreviewPlaying(bool isPlaying) { isEditorPreviewPlaying_ = isPlaying; }
	bool IsEditorPreviewPlaying() const { return isEditorPreviewPlaying_; }

	CG2::Engine::Camera* GetCamera() { return camera_.get(); }

	const CG2::Engine::Camera* GetCamera() const { return camera_.get(); }
	CG2::Engine::FlyCamera* GetDebugCamera() { return debugFlyCamera_.get(); }
	const CG2::Engine::FlyCamera* GetDebugCamera() const { return debugFlyCamera_.get(); }
	
	// 現在アクティブなカメラ（ゲームカメラ or デバッグカメラ）を取得
	CG2::Engine::Camera* GetActiveCamera() const;

	// シネマティックロックオンカメラの有効化設定（切替時は補間状態も自動でリセット）
	void SetCinematicLockOnEnabled(bool enabled) {
		isCinematicLockOnCameraEnabled_ = enabled;
		isCinematicLockOnCameraInitialized_ = false;
	}
	bool IsCinematicLockOnEnabled() const { return isCinematicLockOnCameraEnabled_; }

	// シネマティックカメラの状態リセット
	void ResetCinematicCamera() { isCinematicLockOnCameraInitialized_ = false; }

	// 指定カメラへロックオン中のシネマティックカメラ演出を適用する
	void UpdateCinematicLockOnCamera(CG2::Engine::Camera* targetCamera, const Enemy* lockedEnemy, const Vector3& playerPosition);

private:
	// 通常ゲームプレイ時のカメラ更新
	void UpdateGameplayCamera(const Vector3& playerPosition);

	std::unique_ptr<CG2::Engine::Camera> camera_;
	std::unique_ptr<CG2::Engine::FlyCamera> debugFlyCamera_;

	bool isDebugCameraActive_ = false;
	bool isEditorPreviewPlaying_ = true;

	// シネマティックカメラ関連の変数
	bool isCinematicLockOnCameraEnabled_ = false;
	bool isCinematicLockOnCameraInitialized_ = false;
	Vector3 cinematicLockOnCameraPosition_ = { 0.0f, 0.0f, 0.0f };
	Quaternion cinematicLockOnCameraRotation_ = { 0.0f, 0.0f, 0.0f, 1.0f };
	Vector3 cinematicLockOnCameraFocus_ = { 0.0f, 0.0f, 0.0f };
	Vector3 cinematicLockOnCameraBackDirection_ = { 0.0f, 0.0f, 1.0f };
	float cinematicLockOnCameraSideSign_ = 1.0f;
	float cinematicLockOnCameraSeparation_ = 0.0f;
	CameraSettings settings_{};
};
