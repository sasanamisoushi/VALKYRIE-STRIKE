#pragma once
#include "engine/Utility/ObjectView.h"
#include "3D/Object3d.h"
#include "engine/Input/Input.h"
#include "engine/Camera/Camera.h"
#include "engine/math/MyMath.h"
#include "3D/Animation.h"
#include <memory>
#include "BoosterEffect.h"
#include "BoostState.h"
#include "PlayerPresentationController.h"
#include "Game/combat/JammingState.h"
#include <string>
#include <list>
#include <map>
#include <array>
#include <vector>

class Obstacle;

enum class PlayerMode {
    Fighter,  // 高速飛行
    Gerwalk,  // ホバリング
    Battroid  // 人型
};

struct PlayerModeParams {
    float maxMoveSpeed = 0.22f;
    float moveAcceleration = 0.018f;
    float moveDamping = 0.90f;
    float pitchSpeed = 0.015f;
    float yawSpeed = 0.014f;
    float rollSpeed = 0.025f;
    bool canGuard = false;
    bool canMelee = false;
    int maxMultiLock = 4;
    float normalDamageMultiplier = 1.0f;
    float normalFireRateMultiplier = 1.0f;
    float multiLockAcquireRateMultiplier = 1.0f;
    float missileReloadRateMultiplier = 1.0f;
    float lockOnAngleDot = 0.0f;
    float maxLockOnDistance = 1000.0f;
};

// 形態切替を位置取りアクションとして調整するための値。
// 秒ベースの値は 60 FPS のゲームループ内でフレーム数へ換算して使用する。
struct TransformPhysicsParams {
    float fgBrakeDuration = 0.25f;
    float fgBrakeDamping = 0.05f;
    float fgTurnBoostMult = 2.5f;
    float gfChargeDuration = 0.15f;
    float gfBoostDuration = 0.80f;
    float gfInitialSpeedMul = 1.7f;
    float cameraBlendDuration = 0.30f;
    float gfCameraFovDegrees = 12.0f;
    float gfCameraExtraBack = 2.4f;
    float gfCameraFollowSpeed = 6.2f;
    float gfHomingCutTime = 0.30f;
    float transformCooldown = 0.35f;
};

class Player {
public:
    static constexpr int kMaxHP = 5;
	enum class FighterCameraMode { Behind = 0, TargetBlend = 1 };
	enum class FighterMouseMode { VirtualStick = 0, Direct = 1 };

    // 初期化（読み込むモデルの名前を渡す）
    void Initialize(const std::string &modelName);

    // 毎フレームの更新（キーボード入力による移動と回転）
    void Update(CG2::Engine::ObjectView<const Obstacle> obstacles, const Vector3 *lockOnTarget = nullptr);

    // 描画
    void Draw(CG2::Engine::Camera* camera = nullptr, bool drawEffects = true);
    // 不透明な背景・地形の描画後に加算／半透明エフェクトを重ねる。
    void DrawEffects(CG2::Engine::Camera* camera);

    // 更新だけしてロジックを動かさない処理（シミュレーション時など用）
    // 演出用では入力を読まずにモデル・アニメーションだけ更新できる。
	// advanceState を false にすると、編集モード停止中でも描画用の行列だけを更新し、
	// アニメーション・ガード・補間などのゲーム時間は進めない。
	void UpdateModel(bool allowInput = true, bool advanceState = true);

    // カメラへの追従（Debug用のカメラではなく、本番用カメラをプレイヤーの後ろに置く処理）

    
    void UpdateCamera(CG2::Engine::Camera *camera, const Vector3 *targetPos = nullptr, bool allowInput = true,
        CG2::Engine::ObjectView<const Obstacle> obstacles = nullptr);
    void SyncRotationToLastCameraDirection();

    Vector3 GetPosition() const { return position_; }
    Vector3 GetVelocity() const { return velocity_; }
	void SetFighterCameraMode(FighterCameraMode mode) { fighterCameraMode_ = mode; }
	FighterCameraMode GetFighterCameraMode() const { return fighterCameraMode_; }
	void SetFighterMouseMode(FighterMouseMode mode) { fighterMouseMode_ = mode; }
	FighterMouseMode GetFighterMouseMode() const { return fighterMouseMode_; }
	void SetFighterVirtualStickDeadzone(float value);
	float GetFighterVirtualStickDeadzone() const { return fighterVirtualStickDeadzone_; }
	void SetFighterVirtualStickTurnMultiplier(float value);
	float GetFighterVirtualStickTurnMultiplier() const { return fighterVirtualStickTurnMultiplier_; }
    Quaternion GetQuaternion() const { return quaternion_; }
    const CG2::Engine::Object3d* GetObject3d() const { return object_.get(); }
    const BoosterEffect* GetBoosterEffect() const { return boosterEffect_.get(); }
    void UpdateBoosterEditorPreview() {
        if (boosterEffect_) {
            boosterEffect_->UpdateEditorPreview(position_, quaternion_, static_cast<int>(currentMode_));
        }
    }
    void RefreshBoosterPlacement() {
        if (boosterEffect_) {
            boosterEffect_->RefreshPlacement(position_, quaternion_, static_cast<int>(currentMode_));
        }
    }
    void SetBoosterPlacementMarkersVisible(bool visible) {
        if (boosterEffect_) {
            boosterEffect_->SetPlacementMarkersVisible(visible);
        }
    }
    void SetBoosterEditorPreviewAcceleration(bool enabled) {
        if (boosterEffect_) {
            boosterEffect_->SetEditorPreviewAcceleration(enabled);
        }
    }
    void SetBoosterEffectSettings(const BoosterEffect::EffectSettings& settings) {
        if (boosterEffect_) {
            boosterEffect_->SetEffectSettings(settings);
        }
    }
    void ResetBoosterEffectSettings() {
        if (boosterEffect_) {
            boosterEffect_->ResetEffectSettings();
        }
    }
    void SetBoosterPlacementSettings(int mode, const BoosterEffect::PlacementSettings& settings) {
        if (boosterEffect_) {
            boosterEffect_->SetPlacementSettings(mode, settings);
        }
    }
    void SetBoosterBaseThrusterSettings(int mode, size_t index, const BoosterEffect::BaseThrusterSettings& settings) {
        if (boosterEffect_) {
            boosterEffect_->SetBaseThrusterSettings(mode, index, settings);
        }
    }
    void ResetBoosterPlacementAdjustment(int mode) {
        if (boosterEffect_) {
            boosterEffect_->ResetPlacementAdjustment(mode);
        }
    }
    bool AddBoosterExtraThruster(int mode) {
        return boosterEffect_ ? boosterEffect_->AddExtraThruster(mode) : false;
    }
    void SetBoosterExtraThrusterSettings(int mode, size_t index, const BoosterEffect::ExtraThrusterSettings& settings) {
        if (boosterEffect_) {
            boosterEffect_->SetExtraThrusterSettings(mode, index, settings);
        }
    }
    void RemoveBoosterExtraThruster(int mode, size_t index) {
        if (boosterEffect_) {
            boosterEffect_->RemoveExtraThruster(mode, index);
        }
    }
    bool SaveBoosterSettings(const std::string& filePath) const {
        return boosterEffect_ ? boosterEffect_->SaveSettings(filePath) : false;
    }
    bool LoadBoosterSettings(const std::string& filePath) {
        return boosterEffect_ ? boosterEffect_->LoadSettings(filePath) : false;
    }
    // ワープなどの演出で使う、機体全体の表示アルファ。
    void SetPresentationAlpha(float alpha) { presentationController_.SetPresentationAlpha(alpha); }
    float GetPresentationAlpha() const { return presentationController_.GetPresentationAlpha(); }
	// ワープ面の向こう側を描かないための、演出中だけ使うワールド空間クリップ面。
	void SetPresentationClipPlane(const Vector3& normal, float distance);
	void ClearPresentationClipPlane();
	// ワープ中は、機体後端が出口面を通過するまでノズル・噴射を描画しない。
	void SetPresentationThrustersVisible(bool visible) { presentationController_.SetPresentationThrustersVisible(visible); }
    void SetBoosterPlumeEnabled(bool enabled) {
        if (boosterEffect_) {
            boosterEffect_->SetThrusterPlumeEnabled(enabled);
        }
    }
    Vector3 GetWorldHalfExtents() const;
    float GetCollisionRadius() const;
    OBB GetOBB() const;
    const std::string& GetModelName() const { return modelName_; }

    Vector3 GetForwardVector() const; // 今向いている方向（ミサイル発射などに使う）
    Vector3 GetAttackDirection() const; // 必殺技中は操作中の照準方向を返す
    // 境界接近警告用ゲッター
    bool IsNearBoundary() const { return isNearBoundary_; }
    float GetBoundaryWarningIntensity() const { return boundaryWarningIntensity_; }
    Vector3 GetBoundaryAlertPosition() const { return boundaryAlertPosition_; }
    Vector3 GetBoundaryAlertNormal() const { return boundaryAlertNormal_; }
    bool IsNearWallBoundary() const { return isNearWallBoundary_; }
    float GetWallBoundaryWarningIntensity() const { return wallBoundaryWarningIntensity_; }
    Vector3 GetWallBoundaryAlertPosition() const { return wallBoundaryAlertPosition_; }
    Vector3 GetWallBoundaryAlertNormal() const { return wallBoundaryAlertNormal_; }
    bool IsNearCeilingBoundary() const { return isNearCeilingBoundary_; }
    float GetCeilingBoundaryWarningIntensity() const { return ceilingBoundaryWarningIntensity_; }
    Vector3 GetCeilingBoundaryAlertPosition() const { return ceilingBoundaryAlertPosition_; }
    Vector3 GetCeilingBoundaryAlertNormal() const { return ceilingBoundaryAlertNormal_; }
    void SetBoundaryWarningThreshold(float distance) { boundaryWarningThreshold_ = (std::max)(distance, 1.0f); }

    // セッター
    void SetPosition(const Vector3 &position) {
        position_ = position;
        if (object_) {
            object_->SetTranslate(position_);
            object_->Update();
        }
    }
	void SetScale(const Vector3& scale) {
		modelScale_ = scale;
		// UpdateModel が currentDrawScale_ を描画オブジェクトへ戻すため、ここも同時に更新する。
		currentDrawScale_ = scale;
		targetDrawScale_ = scale;
		if (object_) {
			object_->SetScale(scale);
		}
		if (boosterEffect_) {
			boosterEffect_->SetPlayerModelScale(scale.x);
		}
	}
    void SetRotation(const Vector3 &eulerRotation);
    void SetVelocity(const Vector3& velocity) { velocity_ = velocity; }

    // タイトルなど、入力を受け付けない演出専用の更新。
    void UpdatePresentation(const Vector3& position, const Vector3& eulerRotation,
        float speed, bool isBoosting);

    void OnCollision();
    void TakeDamage(int damage);
    bool IsDead() const { return isDead_; }
    int GetHP() const { return hp_; }
    int GetMaxHP() const { return maxHP_; }
    void SetMaxHP(int maxHP);
    void SetSpecialAttackActive(bool active);
    bool IsSpecialAttackActive() const { return isSpecialAttackActive_; }
    bool IsSpecialAttackCutIn() const { return isSpecialAttackActive_ && specialAttackFiringFrame_ < 0; }
    void SetSpecialAttackPresentation(float cutInProgress, int firingFrame, int firingDuration) {
        specialAttackCutInProgress_ = cutInProgress;
        specialAttackFiringFrame_ = firingFrame;
        specialAttackFiringDuration_ = firingDuration;
    }
    void SetSongActive(bool active);
    bool IsSongActive() const { return isSongActive_; }
    bool IsDodging() const { return dodgeTimer_ > 0; }
    bool ConsumeDodgeMissileLaunch() {
        const bool pending = dodgeMissileLaunchPending_;
        dodgeMissileLaunchPending_ = false;
        return pending;
    }
    bool IsHomingCutActive() const { return homingCutFramesRemaining_ > 0; }
    bool IsTransformBoostActive() const { return transformBoostFramesRemaining_ > 0; }
    float GetBoostHeatRatio() const { return boostState_.GetHeatRatio(); }
    bool IsBoostOverheated() const { return boostState_.IsOverheated(); }
    bool IsBoosting() const { return boostState_.IsBoosting(); }
    bool IsTransformCameraActive() const { return transformCameraFramesRemaining_ > 0 || transformChargeFramesRemaining_ > 0 || transformBoostFramesRemaining_ > 0; }
    bool IsGuarding() const { return isGuarding_; }
    void ApplyJamming() { if (!isDead_) jammingStatus_.Apply(); }
    void ClearJamming() { jammingStatus_.Reset(); }
    bool IsJammed() const { return !isDead_ && jammingStatus_.IsActive(); }
    int GetJammingRemainingFrames() const { return jammingStatus_.GetRemainingFrames(); }
    
    bool IsMeleeAttacking() const { return isMeleeAttacking_; }
    OBB GetMeleeHitbox() const;
    int GetMeleeDamage() const { return 50; } // 近接攻撃の大ダメージ

    // モード関連
    static constexpr size_t kModeCount = 3;
    static constexpr bool IsValidMode(PlayerMode mode) {
        const int index = static_cast<int>(mode);
        return index >= 0 && index < static_cast<int>(kModeCount);
    }
    void ChangeMode(PlayerMode newMode, bool ignoreCooldown = false);
    PlayerMode GetCurrentMode() const { return currentMode_; }
    const PlayerModeParams& GetModeParams(PlayerMode mode) const {
        if (!IsValidMode(mode)) {
            return modeParams_[static_cast<size_t>(PlayerMode::Fighter)];
        }
        return modeParams_[static_cast<size_t>(mode)];
    }
    void SetModeParams(PlayerMode mode, const PlayerModeParams& params);
    const TransformPhysicsParams& GetTransformPhysicsParams() const { return transformPhysicsParams_; }
    void SetTransformPhysicsParams(const TransformPhysicsParams& params);

    // アニメーション関連デバッグ用ゲッターセッター
    float GetAnimationTime() const { return animationTime_; }
    void SetAnimationTime(float time) { animationTime_ = time; }
    float GetTargetAnimationTime() const { return targetAnimationTime_; }
    void SetTargetAnimationTime(float time) { targetAnimationTime_ = time; }
    float GetAnimationDuration() const { return animationData_.duration; }
    bool IsAnimDebugActive() const { return isAnimDebugActive_; }
    void SetAnimDebugActive(bool active) { isAnimDebugActive_ = active; }

    const CG2::Engine::Skeleton& GetSkeleton() const { return skeleton_; }

    void SetOverrideAnimation(const CG2::Engine::Animation* animation) { overrideAnimation_ = animation; }
    const CG2::Engine::Animation* GetOverrideAnimation() const { return overrideAnimation_; }

    void PlayActionAnimation(const std::string& actionName);
    void StopActionAnimation();

private:
    BoostState boostState_;
	float currentCameraRoll = 0.0f;
    // Update() からのみ使う内部の更新手順。外部の Scene や UI から
    // プレイヤーの状態を途中で変更できないよう、公開 API には含めない。
    void Destroy();
    void Move(bool rotationLocked = false);
    void CheckCollision(CG2::Engine::ObjectView<const Obstacle> obstacles);
    void UpdateLockOnRotation(const Vector3& targetPos);

    void ApplyBattroidProceduralWalk();
    void ApplyGuardPose(float blendWeight);
    bool IsTransformPlayerModel() const;

	std::unique_ptr<CG2::Engine::Object3d> object_;
	PlayerPresentationController presentationController_;
	std::string modelName_;
	Vector3 modelScale_ = { 1.0f, 1.0f, 1.0f };
    Vector3 currentDrawScale_ = { 1.0f, 1.0f, 1.0f };
    Vector3 targetDrawScale_ = { 1.0f, 1.0f, 1.0f };

    PlayerMode currentMode_ = PlayerMode::Fighter;
	FighterCameraMode fighterCameraMode_ = FighterCameraMode::TargetBlend;
	FighterMouseMode fighterMouseMode_ = FighterMouseMode::Direct;
	float fighterVirtualStickDeadzone_ = 0.15f;
	float fighterVirtualStickTurnMultiplier_ = 2.0f;
    std::array<PlayerModeParams, kModeCount> modeParams_{};
    TransformPhysicsParams transformPhysicsParams_{};
    int transformBrakeFramesRemaining_ = 0;
    int transformTurnBoostFramesRemaining_ = 0;
    int transformBoostFramesRemaining_ = 0;
    int transformChargeFramesRemaining_ = 0;
    Vector3 transformLaunchDirection_ = { 0.0f, 0.0f, 1.0f };
    float transformLaunchCruiseSpeed_ = 0.0f;
    int transformCameraFramesRemaining_ = 0;
    int transformCameraTotalFrames_ = 1;
    int transformBrakeCameraFramesRemaining_ = 0;
    int transformBrakeCameraTotalFrames_ = 1;
    Vector3 transformCameraStartOffset_{};
    Quaternion transformCameraStartRotation_ = { 0.0f, 0.0f, 0.0f, 1.0f };
    Quaternion cameraFollowRotation_ = { 0.0f, 0.0f, 0.0f, 1.0f };
    int homingCutFramesRemaining_ = 0;
    int transformCooldownFramesRemaining_ = 0;

    Vector3 position_ = { 0.0f, 0.0f, 0.0f };
    Vector3 velocity_ = { 0.0f, 0.0f, 0.0f };
    Quaternion quaternion_ = { 0.0f, 0.0f, 0.0f, 1.0f }; // 単位クォータニオン（無回転）
    float smoothedFighterTurnInput_ = 0.0f;
    float fighterBankAngle_ = 0.0f;
    float cameraPitch_ = 0.0f;
    Vector3 lastCameraDirection_ = { 0.0f, 0.0f, 1.0f };
    // 自機位置には即時追従し、相対オフセット・注視点・距離だけを補間する。
    Vector3 cameraFollowPosition_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cameraFollowLookTarget_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cameraFollowOffset_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cameraFollowLookOffset_ = { 0.0f, 0.0f, 0.0f };
    float currentCameraDistance_ = 8.0f;
    bool isCameraFollowInitialized_ = false;
    // ロックオン解除時に、敵を注視していたカメラを自機追従へ自然に戻すための状態。
    bool wasCameraLockOnActive_ = false;
    float cameraLockReleaseProgress_ = 1.0f;
    Vector3 cameraLockReleaseDirection_ = { 0.0f, 0.0f, 1.0f };
    Vector3 cameraLockReleaseFocusOffset_ = { 0.0f, 0.0f, 0.0f };

    bool isDead_ = false;
    JammingStatus jammingStatus_;
    int maxHP_ = kMaxHP;
    int hp_ = kMaxHP;
    bool isSpecialAttackActive_ = false;
    float specialAttackCameraYaw_ = 0.0f;
    float specialAttackCameraPitch_ = 0.0f;
    float specialAttackCutInProgress_ = 0.0f;
    int specialAttackFiringFrame_ = -1;
    int specialAttackFiringDuration_ = 180;
    bool specialAttackCameraPending_ = false;
    Vector3 specialAttackCameraStartOffset_{};
    float specialAttackCameraStartFov_ = 0.6f;
    bool isSongActive_ = false;
    static constexpr int kDodgeDurationFrames = 16;
    static constexpr int kDodgeCooldownFrames = 30;
    int dodgeTimer_ = 0;
    int dodgeCooldownTimer_ = 0;
    float dodgeDirection_ = 0.0f;
    bool dodgeMissileLaunchPending_ = false;
    bool isGuarding_ = false;
    float guardScale_ = 0.0f;
    float guardPoseWeight_ = 0.0f;
    
    bool isMeleeAttacking_ = false;
    int meleeTimer_ = 0;

    CG2::Engine::Animation animationData_;
    CG2::Engine::Skeleton skeleton_;
    float animationTime_ = 0.0f;
    float targetAnimationTime_ = 0.0f;
    float battroidWalkTime_ = 0.0f;
    bool enableSkinning_ = false;
    bool isAnimDebugActive_ = false;
    bool isBattroidWalking_ = false;
    const CG2::Engine::Animation* overrideAnimation_ = nullptr;

    std::map<std::string, CG2::Engine::Animation> actionAnimations_;
    CG2::Engine::Animation* currentActionAnim_ = nullptr;
    float actionAnimTime_ = 0.0f;
    bool isPlayingAction_ = false;

    // 境界接近警告用
    bool isNearBoundary_ = false;
    float boundaryWarningIntensity_ = 0.0f;
    Vector3 boundaryAlertPosition_ = {0.0f, 0.0f, 0.0f};
    Vector3 boundaryAlertNormal_ = {0.0f, 0.0f, 1.0f};
    bool isNearWallBoundary_ = false;
    float wallBoundaryWarningIntensity_ = 0.0f;
    Vector3 wallBoundaryAlertPosition_ = {0.0f, 0.0f, 0.0f};
    Vector3 wallBoundaryAlertNormal_ = {0.0f, 0.0f, 1.0f};
    bool isNearCeilingBoundary_ = false;
    float ceilingBoundaryWarningIntensity_ = 0.0f;
    Vector3 ceilingBoundaryAlertPosition_ = {0.0f, 0.0f, 0.0f};
    Vector3 ceilingBoundaryAlertNormal_ = {0.0f, 1.0f, 0.0f};
    float boundaryWarningThreshold_ = 50.0f;

    std::unique_ptr<BoosterEffect> boosterEffect_;
};


