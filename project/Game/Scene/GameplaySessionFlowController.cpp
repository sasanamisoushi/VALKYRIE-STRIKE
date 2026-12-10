#include "GameplaySessionFlowController.h"

#include "BossClearSequenceController.h"
#include "BossEncounterState.h"
#include "CombatAlertState.h"
#include "DamageFeedbackState.h"
#include "EnemyDefeatEffectController.h"
#include "EnemySpawnManager.h"
#include "Game/Player/Player.h"
#include "Game/Scene/ResultData.h"
#include "engine/Scene/SceneManager.h"
#include "Game/Scene/TitleScene.h"
#include "Game/bullet/MissileManager.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/obstacle/Obstacle.h"
#include "GameOverSequence.h"
#include "GameplayAudioController.h"
#include "LockOnManager.h"
#include "PauseMenuState.h"
#include "ReturnToTitleTransition.h"
#include "TargetSelectionState.h"
#include "TutorialGoalMarker.h"
#include "TutorialPhaseController.h"
#include "TutorialProgressTracker.h"
#include "TutorialRequirementsManager.h"
#include "SongState.h"
#include "SpecialAttackState.h"
#include "3D/Object3dCommon.h"
#include "Game/base/GameStartTransition.h"
#include "IntroBoostState.h"
#include "TitleBackgroundEnemyState.h"
#include "TitleLaunchState.h"
#include "WarpExitPresentationState.h"
#include "engine/Camera/Camera.h"
#include "engine/Graphics/PostEffect.h"
#include "engine/Input/Input.h"
#include "engine/Particle/ExplosionManager.h"

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace {
	Vector3 AddVec3(const Vector3& a, const Vector3& b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	Vector3 SubtractVec3(const Vector3& a, const Vector3& b) {
		return { a.x - b.x, a.y - b.y, a.z - b.z };
	}

	Vector3 ScaleVec3(const Vector3& v, float s) {
		return { v.x * s, v.y * s, v.z * s };
	}

	Vector3 NormalizeOrVec3(const Vector3& value, const Vector3& fallback) {
		const float len = CG2::Engine::MyMath::Length(value);
		if (len <= 0.0001f) {
			return fallback;
		}
		return { value.x / len, value.y / len, value.z / len };
	}
}

void GameplaySessionFlowController::ApplyInitialStageTransition(const InitialStageTransitionContext& context) const {
	if (context.isAutoFlightMode || context.isAttractDemoMode || !context.player) {
		return;
	}
	GameStartTransitionData titleTransition;
	if (!GameStartTransition::Consume(titleTransition)) {
		return;
	}
	if (context.tutorialController) {
		context.tutorialController->Reset(titleTransition.stage == GameStartStage::Tutorial);
	}
	if (context.tutorialProgress) {
		context.tutorialProgress->Reset();
	}
	if (context.tutorialGoalMarker) {
		context.tutorialGoalMarker->Reset();
	}
	if (context.tutorialController && context.tutorialController->IsEnabled()) {
		if (context.clearCombatants) context.clearCombatants();
	}
	if (context.warpExitPresentation) {
		context.warpExitPresentation->Start(*context.player);
		if (context.introBoostState) {
			context.introBoostState->Reset(context.warpExitPresentation->GetYaw());
		}
	}
}

void GameplaySessionFlowController::ActivateFromWarp(const WarpActivationContext& context) const {
	if (context.titleLaunchState) context.titleLaunchState->Reset();
	if (context.titleBackgroundEnemyState) context.titleBackgroundEnemyState->Reset();

	if (context.camera) {
		CG2::Engine::Object3dCommon::GetInstance()->SetDefaultCamera(context.camera);
	}

	if (context.reloadSceneJson) {
		context.reloadSceneJson();
	}
	if (context.prepareStageObstacles) context.prepareStageObstacles();

	if (context.applyAudioSettings) {
		context.applyAudioSettings();
	}

	if (context.player) {
		context.player->SetSpecialAttackActive(false);
		context.player->ChangeMode(PlayerMode::Fighter);
		const Vector3 forward = context.player->GetForwardVector();
		const float baseSpeed = context.player->GetModeParams(PlayerMode::Fighter).maxMoveSpeed * 0.8f;
		context.player->SetVelocity({ forward.x * baseSpeed, forward.y * baseSpeed, forward.z * baseSpeed });
	}

	GameStartTransitionData titleTransition;
	GameStartTransition::Consume(titleTransition);
	if (context.introBoostState) context.introBoostState->Reset();
	if (context.gameOverSequence) context.gameOverSequence->Reset();
	if (context.combatAlertState) context.combatAlertState->Reset();
	if (context.damageFeedbackState) context.damageFeedbackState->Reset();
	if (context.bossClearSequence) context.bossClearSequence->Reset();
	if (context.resetSessionProgress) context.resetSessionProgress();
	if (context.pauseMenuState) context.pauseMenuState->Reset();
	if (context.tutorialController) context.tutorialController->Reset(context.tutorialController->IsEnabled());
	if (context.tutorialProgress) context.tutorialProgress->Reset();
	if (context.tutorialGoalMarker) context.tutorialGoalMarker->Reset();
}

void GameplaySessionFlowController::ResetEditorPreview(const EditorPreviewResetContext& context) const {
	// チュートリアルの敵は scene.json ではなく BeginTutorialCombat() が専用に生成する。
	// 訓練中は現在の配置を保ったまま編集停止へ移行する。
	const bool preserveTutorialLayout = context.tutorialController &&
		context.tutorialController->IsEnabled() &&
		context.tutorialController->GetPhase() != TutorialPhase::Disabled;
	Vector3 tutorialPlayerPosition{};
	Vector3 tutorialPlayerForward{};
	PlayerMode tutorialPlayerMode = PlayerMode::Fighter;
	if (preserveTutorialLayout && context.player) {
		tutorialPlayerPosition = context.player->GetPosition();
		tutorialPlayerForward = context.player->GetForwardVector();
		tutorialPlayerMode = context.player->GetCurrentMode();
	}

	if (context.stopPreview) context.stopPreview();
	if (context.gameOverSequence) {
		context.gameOverSequence->Reset();
	}
	if (context.combatAlertState) {
		context.combatAlertState->Reset();
	}
	if (context.damageFeedbackState) {
		context.damageFeedbackState->Reset();
	}
	if (context.bossClearSequence) {
		context.bossClearSequence->Reset();
	}
	if (context.enemyDefeatEffectController) {
		context.enemyDefeatEffectController->Clear();
	}
	if (context.clearAllEnemyReferences) {
		context.clearAllEnemyReferences();
	}
	if (context.lockOnManager) {
		context.lockOnManager->CancelMultiLock();
	}

	if (CG2::Engine::PostEffect::GetInstance()) {
		CG2::Engine::PostEffect::GetInstance()->SetEffectType(0);
	}

	if (context.player && context.playerModelName) {
		context.player->Initialize(context.playerModelName);
	}
	if (context.missileManager) {
		context.missileManager->Initialize(context.particleManager);
	}
	if (context.enemyBulletManager) {
		context.enemyBulletManager->Initialize();
	}
	if (context.explosionManager) {
		context.explosionManager->Initialize(context.particleManager);
	}

	if (preserveTutorialLayout) {
		// Initialize() によるプレイヤーの初期位置への巻き戻しも防ぐ。
		if (context.player) {
			context.player->SetPosition(tutorialPlayerPosition);
			context.player->ChangeMode(tutorialPlayerMode);
			const float horizontalLength = std::sqrt(
				tutorialPlayerForward.x * tutorialPlayerForward.x +
				tutorialPlayerForward.z * tutorialPlayerForward.z);
			if (horizontalLength > 0.0001f) {
				const float yaw = std::atan2(tutorialPlayerForward.x, tutorialPlayerForward.z);
				context.player->SetRotation({ 0.0f, yaw, 0.0f });
			}
		}
	} else if (context.reloadSceneJson) {
		context.reloadSceneJson();
	}

	if (!context.isDebugCameraActive && context.player) {
		Vector3* targetPos = nullptr;
		Vector3 enemyPos{};
		if (context.targetSelection) {
			if (const Enemy* lockedEnemy = context.targetSelection->GetLockedEnemy()) {
				enemyPos = lockedEnemy->GetPosition();
				targetPos = &enemyPos;
			}
		}
		context.player->UpdateCamera(context.camera, targetPos);
	}

	if (context.player) {
		context.player->UpdateModel(false, false);
		context.player->UpdateBoosterEditorPreview();
	}
	OutputDebugStringA("[EditorPreview] Reset scene and paused.\n");
}

void GameplaySessionFlowController::CancelPauseForCinematic(
	PauseMenuState& pauseMenuState, bool isSongActive, GameplayAudioController& audioController) const {
	if (!pauseMenuState.IsPaused()) {
		return;
	}
	pauseMenuState.Resume();
	// ポーズ開始時に止めた歌も、演出時間の進行と同じ状態へ戻す。
	audioController.SetSongPaused(isSongActive, false);
}

bool GameplaySessionFlowController::UpdatePauseMenu(const PauseMenuUpdateContext& context) const {
	if (!context.pauseMenuState || !context.audioController) {
		return false;
	}
	if (context.isPauseBlockedByCinematic) {
		CancelPauseForCinematic(*context.pauseMenuState, context.isSongActive, *context.audioController);
		return false;
	}
	if (!context.canUseKeyboardInput) {
		return false;
	}

	CG2::Engine::Input* input = CG2::Engine::Input::GetInstance();
	const bool togglePause = input->TriggerKey(DIK_ESCAPE) || input->TriggerControllerButton(XINPUT_GAMEPAD_START);
	const bool cancelPause = context.pauseMenuState->IsPaused() && input->TriggerControllerButton(XINPUT_GAMEPAD_B);

	if (togglePause || cancelPause) {
		const bool isNowPaused = context.pauseMenuState->Toggle();
		// 歌のループ音もゲーム進行と同じタイミングで止める。
		context.audioController->SetSongPaused(context.isSongActive, isNowPaused);
		return false;
	}

	if (!context.pauseMenuState->IsPaused()) {
		return false;
	}

	const bool navMove = input->TriggerKey(DIK_UP) || input->TriggerKey(DIK_DOWN) ||
		input->TriggerKey(DIK_W) || input->TriggerKey(DIK_S) ||
		input->TriggerControllerInput(CG2::Engine::ControllerInput::DPadUp) || input->TriggerControllerInput(CG2::Engine::ControllerInput::DPadDown) ||
		input->TriggerControllerInput(CG2::Engine::ControllerInput::LeftStickUp) || input->TriggerControllerInput(CG2::Engine::ControllerInput::LeftStickDown);
	if (navMove) {
		context.pauseMenuState->ToggleSelection();
	}

	const bool confirm = input->TriggerKey(DIK_SPACE) || input->TriggerKey(DIK_RETURN) ||
		input->TriggerControllerButton(XINPUT_GAMEPAD_A);
	if (!confirm) {
		return false;
	}

	if (context.pauseMenuState->IsTitleSelected() && context.returnToTitleTransition) {
		StartReturnToTitleTransition(*context.returnToTitleTransition, *context.audioController);
		return true;
	}

	context.pauseMenuState->Resume();
	context.audioController->SetSongPaused(context.isSongActive, false);
	return false;
}

void GameplaySessionFlowController::StartReturnToTitleTransition(
	ReturnToTitleTransition& transition, GameplayAudioController& audioController) const {
	if (!transition.Start()) {
		return;
	}

	// 通信切断: BGMやボイスの音量を即座に落として通信途絶感を出す
	audioController.MuteAllForShutdown();

	// ポストエフェクトを即座に通信切断・シャットダウン初期状態（ノイズ・走査線）に切り替え
	if (CG2::Engine::PostEffect::GetInstance()) {
		CG2::Engine::PostEffect::GetInstance()->SetSystemShutdown(0.0f, 1.0f);
	}
}

bool GameplaySessionFlowController::UpdateReturnToTitleTransition(ReturnToTitleTransition& transition) const {
	const bool transitionFinished = transition.Advance();
	const float progress = transition.GetProgress();

	float glitchIntensity = 1.0f;
	if (progress > 0.85f) {
		glitchIntensity = std::clamp((1.0f - progress) / 0.15f, 0.0f, 1.0f);
	}

	if (CG2::Engine::PostEffect::GetInstance()) {
		CG2::Engine::PostEffect::GetInstance()->SetSystemShutdown(progress, glitchIntensity);
	}

	if (transitionFinished) {
		// 完全暗転到達 -> ポストエフェクトを戻し、タイトル画面へ遷移
		if (CG2::Engine::PostEffect::GetInstance()) {
			CG2::Engine::PostEffect::GetInstance()->SetEffectType(0);
		}
		TitleScene::SetPendingFadeIn(true);
		return true;
	}
	return false;
}



bool GameplaySessionFlowController::UpdateTutorial(const TutorialSessionContext& context) const {
	if (context.isBlocked || !context.tutorialController || !context.tutorialProgress ||
		!context.tutorialRequirements || !context.tutorialGoalMarker ||
		!context.tutorialController->IsEnabled() ||
		context.tutorialController->GetPhase() == TutorialPhase::Disabled) {
		return false;
	}

	CG2::Engine::Input* input = CG2::Engine::Input::GetInstance();
	if (!input) {
		return false;
	}

	// 操作の到達点を先に空間へ置く。リングを通過し、対応する操作も実行した時だけ
	// 次へ進むため、何もない場所でキーを連打する訓練にならない。
	if (context.player) {
		const Vector3 playerPosition = context.player->GetPosition();
		const Vector3 forward = NormalizeOrVec3(context.player->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
		const Vector3 right = NormalizeOrVec3({ forward.z, 0.0f, -forward.x }, { 1.0f, 0.0f, 0.0f });
		const TutorialPhase phase = context.tutorialController->GetPhase();
		const auto ensureCheckpoint = [&](TutorialCheckpoint checkpoint, const Vector3& offset) {
			context.tutorialGoalMarker->EnsureTrainingCheckpoint(checkpoint, AddVec3(playerPosition, offset));
		};

		if (phase == TutorialPhase::Flight) {
			if (!context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightAcceleration)) {
				ensureCheckpoint(TutorialCheckpoint::FlightAcceleration, ScaleVec3(forward, 42.0f));
			} else if (!context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightAltitude)) {
				ensureCheckpoint(TutorialCheckpoint::FlightAltitude,
					AddVec3(ScaleVec3(forward, 28.0f), { 0.0f, 14.0f, 0.0f }));
			} else if (!context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightTurn)) {
				ensureCheckpoint(TutorialCheckpoint::FlightTurn,
					AddVec3(ScaleVec3(forward, 34.0f), ScaleVec3(right, 20.0f)));
			}
		} else if (phase == TutorialPhase::Gerwalk &&
			context.player->GetCurrentMode() == PlayerMode::Gerwalk) {
			if (!context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::GerwalkHover)) {
				ensureCheckpoint(TutorialCheckpoint::GerwalkHover,
					AddVec3(ScaleVec3(forward, 14.0f), { 0.0f, 12.0f, 0.0f }));
			} else if (!context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::GerwalkStrafe)) {
				ensureCheckpoint(TutorialCheckpoint::GerwalkStrafe, ScaleVec3(right, 20.0f));
			}
		}
		context.tutorialGoalMarker->UpdateTrainingCheckpoint(*context.player);
	}

	TutorialPhaseInput tutorialInput;
	tutorialInput.skipRequested = input->TriggerKey(DIK_F8);
	tutorialInput.forwardTriggered = input->TriggerAction(CG2::Engine::PlayerAction::MoveForward);
	// 実際にプレイヤーを動かす入力だけをチュートリアルの達成条件へ渡す。
	// キーコンフィグ後も CG2::Engine::PlayerAction 経由なので、表示している割り当てと判定がずれない。
	tutorialInput.altitudeInput = input->GetMouseDeltaY() != 0 ||
		input->PushAction(CG2::Engine::PlayerAction::PitchUp) || input->PushAction(CG2::Engine::PlayerAction::PitchDown);
	// ファイターの A/D は回避であり、旋回ではない。旋回はマウス左右または TurnLeft/TurnRight を使う。
	tutorialInput.turnTriggered = input->GetMouseDeltaX() != 0 ||
		input->TriggerAction(CG2::Engine::PlayerAction::TurnLeft) || input->TriggerAction(CG2::Engine::PlayerAction::TurnRight);
	tutorialInput.flightAccelerationCheckpointReached =
		context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightAcceleration);
	tutorialInput.flightAltitudeCheckpointReached =
		context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightAltitude);
	tutorialInput.flightTurnCheckpointReached =
		context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::FlightTurn);
	tutorialInput.isGerwalk = context.player && context.player->GetCurrentMode() == PlayerMode::Gerwalk;
	tutorialInput.gerwalkHoverTriggered = input->TriggerAction(CG2::Engine::PlayerAction::MoveUp) || input->TriggerAction(CG2::Engine::PlayerAction::MoveDown);
	// ガウォークでは A/D（または左スティック左右）が横移動になる。
	tutorialInput.gerwalkStrafeTriggered = input->TriggerAction(CG2::Engine::PlayerAction::DodgeLeft) ||
		input->TriggerAction(CG2::Engine::PlayerAction::DodgeRight);
	tutorialInput.gerwalkHoverCheckpointReached =
		context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::GerwalkHover);
	tutorialInput.gerwalkStrafeCheckpointReached =
		context.tutorialGoalMarker->IsTrainingCheckpointComplete(TutorialCheckpoint::GerwalkStrafe);
	tutorialInput.isLocked = context.targetSelection && context.targetSelection->HasAliveLockedEnemy();
	tutorialInput.isFighter = context.player && context.player->GetCurrentMode() == PlayerMode::Fighter;
	tutorialInput.isSongActive = context.songState && context.songState->IsActive();
	tutorialInput.isSpecialAttackActive = context.specialAttackState && context.specialAttackState->IsActive();
	tutorialInput.combatTargetsDefeated = context.combatTargetsDefeated;
	tutorialInput.goalReached = context.tutorialGoalMarker->IsActive() && context.player &&
		CG2::Engine::MyMath::Length(SubtractVec3(context.player->GetPosition(), context.tutorialGoalMarker->GetPosition())) <= 3.5f;
	tutorialInput.completeConfirmed = input->TriggerKey(DIK_RETURN) || input->TriggerKey(DIK_SPACE) ||
		input->TriggerControllerButton(XINPUT_GAMEPAD_A) || input->TriggerControllerButton(XINPUT_GAMEPAD_START);

	const TutorialPhaseResult result = context.tutorialController->Update(
		tutorialInput, *context.tutorialRequirements, *context.tutorialProgress);
	if (result.clearGoal) {
		context.tutorialGoalMarker->Deactivate();
	}
	if (result.beginCombat) {
		if (context.beginCombatTargets) context.beginCombatTargets();
	}
	if (result.beginSongTargets) {
		if (context.beginSongTargets) context.beginSongTargets();
	}
	if (result.beginSpecialAttackTargets) {
		if (context.beginSpecialAttackTargets) context.beginSpecialAttackTargets();
	}
	if (result.activateGoal && context.obstacles) {
		context.tutorialGoalMarker->Activate(context.player, context.obstacles);
	}
	if (result.clearMission && context.player) {
		CG2::Engine::SceneManager::GetInstance()->SetMissionResult({
			MissionResultOutcome::Clear,
			context.defeatedEnemyCount,
			context.player->GetHP(),
			context.gameplayElapsedFrames,
			false,
			MissionStage::Tutorial,
		});
		return true;
	}
	return false;
}
