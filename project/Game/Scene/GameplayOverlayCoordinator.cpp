#include "GameplayOverlayCoordinator.h"

#include "2D/SpriteCommon.h"
#include "engine/Resource/TextureManager.h"
#include "AttractDemoState.h"
#include "BossClearSequenceController.h"
#include "BossEncounterState.h"
#include "Game/enemy/Enemy.h"
#include "Game/base/GameSettings.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/Debug/ImGuiManager.h"
#include "engine/math/MyMath.h"
#include "GameOverSequence.h"
#include "IntroBoostState.h"
#include "LockOnManager.h"
#include "PauseMenuState.h"
#include "ReturnToTitleTransition.h"
#include "SpecialAttackState.h"
#include "TargetSelectionState.h"
#include "TutorialPhaseController.h"
#include "TutorialRequirementsManager.h"
#include "WarpExitPresentationState.h"
#include "engine/base/WinApp.h"

#include <algorithm>
#include <cmath>

#ifdef CG2_ENABLE_GAME_UI
#include <externals/imgui/imgui.h>
#endif

namespace {
	float SmoothStep01(float value) {
		value = std::clamp(value, 0.0f, 1.0f);
		return value * value * (3.0f - 2.0f * value);
	}

#ifdef CG2_ENABLE_GAME_UI
	void DrawEnemyDirectionRing(const GameplayOverlayDrawContext& context, float screenWidth, float screenHeight) {
		if (!context.player || !ImGui::GetCurrentContext()) {
			return;
		}

		float minX = 0.0f, minY = 0.0f, maxX = screenWidth, maxY = screenHeight;
		if (CG2::Engine::ImGuiManager::IsVisible() &&
			!CG2::Engine::FlyCamera::GetGameViewBounds(minX, minY, maxX, maxY)) {
			return;
		}
		const float width = maxX - minX;
		const float height = maxY - minY;
		if (width <= 0.0f || height <= 0.0f) {
			return;
		}

		ImDrawList* drawList = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
		const ImVec2 center{ (minX + maxX) * 0.5f, (minY + maxY) * 0.5f };
		// 設定値を使い、Game View の端から矢印がはみ出さない範囲に収める。
		const float maxRadius = (std::max)(20.0f, (std::min)(width, height) * 0.5f - 20.0f);
		const float radius = (std::min)(GameSettings::GetInstance().GetEnemyDirectionRingRadius(), maxRadius);
		const float markerSize = (std::clamp)(radius * 0.08f, 10.0f, 18.0f);
		const Enemy* lockedEnemy = context.targetSelection->GetLockedEnemy();
		

		drawList->PushClipRect(ImVec2(minX, minY), ImVec2(maxX, maxY), true);
		for (const Enemy* enemy : context.enemies) {
			if (!enemy || enemy->IsDead()) {
				continue;
			}
			const Vector3 worldPosition = enemy->GetAimPosition();
			const Vector3 cameraPosition = CG2::Engine::MyMath::Transform(
				worldPosition, context.activeCamera->GetViewMatrix());
			const Vector3 screenPosition = CG2::Engine::MyMath::WorldToScreen(
				worldPosition, context.activeCamera->GetViewProjectionMatrix(), width, height);
			if (cameraPosition.z > 0.0f && screenPosition.z >= 0.0f && screenPosition.z <= 1.0f &&
				screenPosition.x >= 0.0f && screenPosition.x <= width &&
				screenPosition.y >= 0.0f && screenPosition.y <= height) {
				continue;
			}

			// 背面では投影座標を使わず、カメラ空間の左右・上下から方向を求める。
			float directionX = cameraPosition.z > 0.0f ? screenPosition.x - width * 0.5f : cameraPosition.x;
			float directionY = cameraPosition.z > 0.0f ? screenPosition.y - height * 0.5f : -cameraPosition.y;
			const float length = std::sqrt(directionX * directionX + directionY * directionY);
			if (length < 0.001f) {
				directionY = 1.0f; // 真後ろは下方向へ表示する。
			} else {
				directionX /= length;
				directionY /= length;
			}
			
			const ImVec2 tip{ center.x + directionX * (radius + markerSize),
				center.y + directionY * (radius + markerSize) };
			const ImVec2 base{ center.x + directionX * (radius - markerSize * 0.5f),
				center.y + directionY * (radius - markerSize * 0.5f) };
			const ImVec2 left{ base.x - directionY * markerSize * 0.65f,
				base.y + directionX * markerSize * 0.65f };
			const ImVec2 right{ base.x + directionY * markerSize * 0.65f,
				base.y - directionX * markerSize * 0.65f };
			const ImU32 color = enemy == lockedEnemy ? IM_COL32(255, 225, 75, 240)
				: IM_COL32(255, 90, 72, 225);
			drawList->AddTriangleFilled(tip, left, right, color);
		}
			drawList->AddCircle(center, radius, IM_COL32(90, 215, 235, 115), 64, 1.5f);
		
		drawList->PopClipRect();
	}
#endif
}

void GameplayOverlayCoordinator::Initialize() {
	reticleOverlayRenderer_.Initialize();

	CG2::Engine::TextureManager::GetInstance()->LoadTexture("resources/white1x1.png");
	CG2::Engine::TextureManager::GetInstance()->LoadTexture("resources/mission_start_overlay.png");
	CG2::Engine::TextureManager::GetInstance()->LoadTexture("resources/mission_clear_overlay.png");
	CG2::Engine::TextureManager::GetInstance()->LoadTexture("resources/pause_menu_labels.png");

	warpFadeInSprite_ = std::make_unique<CG2::Engine::Sprite>();
	warpFadeInSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");
	warpFadeInSprite_->SetAnchorPoint({ 0.0f, 0.0f });

	gameOverWhiteoutSprite_ = std::make_unique<CG2::Engine::Sprite>();
	gameOverWhiteoutSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");
	gameOverWhiteoutSprite_->SetAnchorPoint({ 0.0f, 0.0f });

	bossCinematicTopBarSprite_ = std::make_unique<CG2::Engine::Sprite>();
	bossCinematicTopBarSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");
	bossCinematicTopBarSprite_->SetAnchorPoint({ 0.0f, 0.0f });

	bossCinematicBottomBarSprite_ = std::make_unique<CG2::Engine::Sprite>();
	bossCinematicBottomBarSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");
	bossCinematicBottomBarSprite_->SetAnchorPoint({ 0.0f, 0.0f });

	missionStartOverlaySprite_ = std::make_unique<CG2::Engine::Sprite>();
	missionStartOverlaySprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/mission_start_overlay.png");
	missionStartOverlaySprite_->SetAnchorPoint({ 0.5f, 0.5f });

	missionClearOverlaySprite_ = std::make_unique<CG2::Engine::Sprite>();
	missionClearOverlaySprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/mission_clear_overlay.png");
	missionClearOverlaySprite_->SetAnchorPoint({ 0.5f, 0.5f });

	pauseOverlaySprite_ = std::make_unique<CG2::Engine::Sprite>();
	pauseOverlaySprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");

	pausePanelSprite_ = std::make_unique<CG2::Engine::Sprite>();
	pausePanelSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/white1x1.png");

	pauseMenuLabelsSprite_ = std::make_unique<CG2::Engine::Sprite>();
	pauseMenuLabelsSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/pause_menu_labels.png");

	combatHudSpriteRenderer_.Initialize();
	radarRenderer_.Initialize();
}

void GameplayOverlayCoordinator::Draw(const GameplayOverlayDrawContext& context) {
	if (!context.activeCamera || !context.enemies || !context.targetSelection) {
		return;
	}

	const float screenWidth = static_cast<float>(CG2::Engine::WinApp::GetClientWidth());
	const float screenHeight = static_cast<float>(CG2::Engine::WinApp::GetClientHeight());

	// 出撃カット中は開始演出だけを重ね、戦闘 HUD・レーダー・照準を一切出さない。
	if ((context.warpExitPresentation && context.warpExitPresentation->IsActive()) ||
		(context.introBoostState && context.introBoostState->IsActive())) {
		if (context.warpExitPresentation) {
			missionStartOverlayRenderer_.Draw(missionStartOverlaySprite_.get(), *context.warpExitPresentation);
		}
		DrawWarpFadeIn(context.warpFadeInAlpha, screenWidth, screenHeight);
		return;
	}

	if (context.isTitleBackgroundMode) {
		// タイトルでは戦闘 HUD を出さず、ロックオン表示だけを残す。
		reticleOverlayRenderer_.DrawTitleBackgroundLockOn(context.targetSelection->GetLockedEnemy(), context.activeCamera);
		return;
	}

	// タイトルへの帰還演出が始まった瞬間から、ゲームプレイ用の HUD・レーダー・
	// 照準・チュートリアルを一切描かない。終了演出だけを最前面に重ねることで、
	// フェード中に一部の UI が残る現象を防ぐ。
	if (context.returnToTitleTransition && context.returnToTitleTransition->IsActive()) {
		returnToTitleOverlayRenderer_.Draw(*context.returnToTitleTransition, pauseOverlaySprite_.get(),
			pausePanelSprite_.get(), screenWidth, screenHeight);
		return;
	}

	// 撃破演出中は通常 HUD を隠し、ボス本体と専用メッセージだけを見せる。
	if (context.bossClearSequence && context.bossClearSequence->IsActive()) {
		bossClearOverlayRenderer_.Draw(
			context.bossClearSequence->GetPhaseState(),
			context.bossClearSequence->GetTimeline(),
			context.bossClearSequence->GetEffectState(),
			BossClearSequenceController::kPhase2FlashDurationSec,
			BossClearSequenceController::kMissionClearDurationSec,
			bossCinematicTopBarSprite_.get(),
			bossCinematicBottomBarSprite_.get(),
			gameOverWhiteoutSprite_.get(),
			missionClearOverlaySprite_.get(),
			screenWidth,
			screenHeight);
		return;
	}

	const CombatHudLayout hudLayout = combatHudSpriteRenderer_.DrawBaseHud({
		screenWidth,
		screenHeight,
		context.songDurationFrames,
		context.player,
		context.enemies,
		context.ammoManager,
		context.songState,
		context.specialAttackState,
	});

	const bool isTutorialEnabled = context.tutorialController && context.tutorialController->IsEnabled();
	const bool isPaused = context.pauseMenuState && context.pauseMenuState->IsPaused();
	const bool isGameOverActive = context.gameOverSequence && context.gameOverSequence->IsActive();

	combatHudOverlayRenderer_.Draw({
		screenWidth,
		screenHeight,
		hudLayout.statusPanelX,
		hudLayout.statusPanelY,
		hudLayout.statusPanelWidth,
		hudLayout.statusPanelHeight,
		hudLayout.ammoPanelX,
		hudLayout.normalAmmoPanelY,
		hudLayout.homingAmmoPanelY,
		hudLayout.normalAmmoTextY,
		hudLayout.homingAmmoTextY,
		hudLayout.gaugeX,
		hudLayout.songGaugeY,
		hudLayout.songGaugeWidth,
		isTutorialEnabled,
		isPaused,
		isGameOverActive,
		context.gameplayElapsedFrames,
		context.player,
		context.activeCamera,
		context.ammoManager,
		context.songState,
		context.specialAttackState,
		context.combatAlertState,
	});

#ifdef CG2_ENABLE_GAME_UI
	const bool showStageObjective = !context.isTitleBackgroundMode && !context.isAttractDemoMode &&
		!isTutorialEnabled && !isPaused && !isGameOverActive;
	stageObjectiveOverlayRenderer_.Draw(showStageObjective, context.player, context.enemies,
		context.bossEncounterState && context.bossEncounterState->IsBossSpawned(), screenWidth, screenHeight);
#endif

	// ポーズ画面と操作案内を重ねると、どちらを読むべきか分かりづらくなる。
	if (!isPaused && context.tutorialController && context.tutorialProgress && context.tutorialRequirements && context.tutorialGoalMarker) {
		tutorialOverlayRenderer_.Draw(*context.tutorialController, *context.tutorialProgress,
			*context.tutorialRequirements, *context.tutorialGoalMarker,
			context.player, context.activeCamera, context.enemies.size(), screenWidth, screenHeight);
	}

	if (context.multiLockChargeState) {
		radarRenderer_.Draw(context.player, context.enemies, context.targetSelection->GetLockedEnemy(),
			*context.multiLockChargeState, context.missileManager);
	}
	// 画面外の敵だけを中央の円周上に表示し、既存の照準表示と重ねない。
#ifdef CG2_ENABLE_GAME_UI
	if (!isPaused && !isGameOverActive && !context.isAttractDemoMode) {
		DrawEnemyDirectionRing(context, screenWidth, screenHeight);
	}
#endif

	const bool isJammed = context.lockOnManager && context.lockOnManager->IsPlayerJammed(context.activeCamera);
	if (context.showDebugTargetCircle) {
		for (const auto& enemy : context.enemies) {
			if (enemy && enemy->IsBoss() && !enemy->IsDead()) {
				reticleOverlayRenderer_.DrawDebugPreviewTargetCircle(enemy, context.activeCamera);
				break;
			}
		}
	}
	reticleOverlayRenderer_.DrawLockAndAimCursor(
		context.player, context.targetSelection->GetLockedEnemy(), context.targetSelection->GetAimAssistEnemy(),
		context.lockOnManager, context.activeCamera, isJammed);
	combatHudSpriteRenderer_.DrawLockedTargetOverheadHp(
		context.targetSelection->GetLockedEnemy(), context.lockOnManager, context.activeCamera, screenWidth, screenHeight);
	if (context.multiLockChargeState) {
		reticleOverlayRenderer_.DrawMultiLockMarkers(
			*context.multiLockChargeState, context.missileManager, context.activeCamera, isJammed);
	}
	if (context.specialAttackState && context.specialAttackState->IsActive() && context.specialMultiLockTargets) {
		reticleOverlayRenderer_.DrawSpecialMultiLockMarkers(
			*context.specialMultiLockTargets, context.activeCamera, isJammed);
	}
	if (context.bossEncounterState) {
		bossIntroOverlayRenderer_.Draw(*context.bossEncounterState, screenWidth, screenHeight);
	}
	DrawPauseOverlay(context, screenWidth, screenHeight);

	// ワープ終了時のホワイトアウトからゲームステージへのフェードイン
	DrawWarpFadeIn(context.warpFadeInAlpha, screenWidth, screenHeight);

	// 機体の爆発中だけ中央に失敗通知を出し、リザルトへ移る前に確実に伝える。
	// ホワイトアウトの進行と同じ比率で消えるため、次の画面へ文字が残らない。
	if (context.gameOverSequence) {
		gameOverOverlayRenderer_.Draw(*context.gameOverSequence, screenWidth, screenHeight);
	}
	if (context.attractDemoState) {
		attractDemoOverlayRenderer_.Draw(
			context.isAttractDemoMode && !isGameOverActive,
			*context.attractDemoState, screenWidth, screenHeight);
	}

	if (isGameOverActive && gameOverWhiteoutSprite_) {
		const float whiteoutProgress = SmoothStep01(
			(static_cast<float>(context.gameOverSequence->GetFrame()) - 96.0f) /
			(static_cast<float>(GameOverSequence::kCinematicFrames) - 96.0f));
		gameOverWhiteoutSprite_->SetPosition({ 0.0f, 0.0f });
		gameOverWhiteoutSprite_->SetSize({ screenWidth, screenHeight });
		gameOverWhiteoutSprite_->SetColor({ 1.0f, 1.0f, 1.0f, whiteoutProgress });
		gameOverWhiteoutSprite_->Update();
		gameOverWhiteoutSprite_->Draw();
	}
}

void GameplayOverlayCoordinator::DrawPauseOverlay(const GameplayOverlayDrawContext& context,
	float screenWidth, float screenHeight) {
	if (context.returnToTitleTransition && context.returnToTitleTransition->IsActive()) {
		returnToTitleOverlayRenderer_.Draw(*context.returnToTitleTransition, pauseOverlaySprite_.get(),
			pausePanelSprite_.get(), screenWidth, screenHeight);
		return;
	}

	if (context.pauseMenuState) {
		pauseMenuOverlayRenderer_.Draw(*context.pauseMenuState, pauseOverlaySprite_.get(),
			pausePanelSprite_.get(), pauseMenuLabelsSprite_.get(), screenWidth, screenHeight);
	}
}

void GameplayOverlayCoordinator::DrawWarpFadeIn(float warpFadeInAlpha, float screenWidth, float screenHeight) {
	if (!warpFadeInSprite_ || warpFadeInAlpha <= 0.001f) {
		return;
	}
	warpFadeInSprite_->SetPosition({ 0.0f, 0.0f });
	warpFadeInSprite_->SetSize({ screenWidth, screenHeight });
	warpFadeInSprite_->SetColor({ 1.0f, 1.0f, 1.0f, warpFadeInAlpha });
	warpFadeInSprite_->Update();
	warpFadeInSprite_->Draw();
}
