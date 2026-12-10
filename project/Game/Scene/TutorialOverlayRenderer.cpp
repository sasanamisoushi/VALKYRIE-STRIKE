#include "TutorialOverlayRenderer.h"

#include "TutorialGoalMarker.h"
#include "TutorialPhaseController.h"
#include "TutorialProgressTracker.h"
#include "TutorialRequirementsManager.h"
#include "Game/Player/Player.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/Debug/ImGuiManager.h"
#include "engine/Input/Input.h"
#include "engine/math/MyMath.h"

#ifdef CG2_ENABLE_GAME_UI
#include <externals/imgui/imgui.h>
#endif

#include <algorithm>
#include <cmath>
#include <string>

namespace {
Vector3 SubtractVector3(const Vector3& lhs, const Vector3& rhs) {
	return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
}

Vector3 NormalizeOrVector3(const Vector3& value, const Vector3& fallback) {
	const float length = CG2::Engine::MyMath::Length(value);
	if (length <= 0.0001f) {
		return fallback;
	}
	return { value.x / length, value.y / length, value.z / length };
}
}

void TutorialOverlayRenderer::Draw(const TutorialPhaseController& controller, const TutorialProgressTracker& progress,
	const TutorialRequirements& requirements, const TutorialGoalMarker& goalMarker,
	const Player* player, CG2::Engine::Camera* navigationCamera, std::size_t remainingEnemyCount,
	float screenWidth, float screenHeight) const {
#ifdef CG2_ENABLE_GAME_UI
	if (controller.GetPhase() == TutorialPhase::Disabled || !ImGui::GetCurrentContext()) {
		return;
	}

	float gameViewMinX = 0.0f;
	float gameViewMinY = 0.0f;
	float gameViewMaxX = screenWidth;
	float gameViewMaxY = screenHeight;
	if (CG2::Engine::ImGuiManager::IsVisible() &&
		!CG2::Engine::FlyCamera::GetGameViewBounds(gameViewMinX, gameViewMinY, gameViewMaxX, gameViewMaxY)) {
		return;
	}
	const float viewScaleX = (gameViewMaxX - gameViewMinX) / (std::max)(screenWidth, 1.0f);
	const float viewScaleY = (gameViewMaxY - gameViewMinY) / (std::max)(screenHeight, 1.0f);
	auto toGameView = [=](float x, float y) {
		return ImVec2(gameViewMinX + x * viewScaleX, gameViewMinY + y * viewScaleY);
	};
	const float scale = (std::min)(viewScaleX, viewScaleY);
	ImDrawList* drawList = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());

	const char* title = "";
	const char* message = "";
	const char* supportText = "";
	std::string progressText;
	std::string inputHint;
	const bool isTransitionFeedbackActive = controller.IsTransitionFeedbackActive();
	float progressRatio = -1.0f;
	const auto actionProgress = [&progressRatio](const char* label, int count, int requiredCount) {
		requiredCount = (std::max)(requiredCount, 1);
		count = (std::clamp)(count, 0, requiredCount);
		progressRatio = static_cast<float>(count) / static_cast<float>(requiredCount);
		return std::string(label) + "  " + std::to_string(count) + " / " + std::to_string(requiredCount);
	};
	const bool useControllerGuide = CG2::Engine::Input::GetInstance()->IsControllerConnected();
	const auto inputForAction = [useControllerGuide](CG2::Engine::PlayerAction action) {
		const CG2::Engine::PlayerActionBinding& binding = CG2::Engine::Input::GetInstance()->GetActionBinding(action);
		if (useControllerGuide && binding.controllerInput != CG2::Engine::ControllerInput::None) {
			return std::string(CG2::Engine::Input::GetControllerInputName(binding.controllerInput));
		}
		if (binding.keyboardKey != 0) {
			return CG2::Engine::Input::GetKeyboardKeyName(binding.keyboardKey);
		}
		if (binding.mouseInput != CG2::Engine::MouseInput::None) {
			return std::string(CG2::Engine::Input::GetMouseInputName(binding.mouseInput));
		}
		if (binding.controllerInput != CG2::Engine::ControllerInput::None) {
			return std::string(CG2::Engine::Input::GetControllerInputName(binding.controllerInput));
		}
		return std::string("未設定");
	};
	int step = 0;
	float highlightX = 0.0f;
	float highlightY = 0.0f;
	float highlightWidth = 0.0f;
	float highlightHeight = 0.0f;
	const float guideHeight = player && player->GetCurrentMode() == PlayerMode::Gerwalk ? 278.0f : 256.0f;

	switch (controller.GetPhase()) {
	case TutorialPhase::Flight:
		step = 1;
		title = "ファイター飛行訓練";
		// 一度に複数の操作を読ませず、未達の操作だけを次の課題として示す。
		if (progress.GetForwardCount() < requirements.forward) {
			message = "前方の緑リングをくぐるように、加速してください。";
			supportText = "FIGHTER // accelerate forward";
			progressText = actionProgress("加速", progress.GetForwardCount(), requirements.forward);
			inputHint = "加速: " + inputForAction(CG2::Engine::PlayerAction::MoveForward);
		} else if (progress.GetAltitudeCount() < requirements.altitude) {
			message = "上空の緑リングへ向けて、高度を調整してください。";
			supportText = "FIGHTER // adjust pitch";
			progressText = actionProgress("高度調整", progress.GetAltitudeCount(), requirements.altitude);
			inputHint = useControllerGuide
				? "機首上下: " + inputForAction(CG2::Engine::PlayerAction::PitchUp) + "・" + inputForAction(CG2::Engine::PlayerAction::PitchDown)
				: "機首上下: マウス上下 または " + inputForAction(CG2::Engine::PlayerAction::PitchUp) + "・" + inputForAction(CG2::Engine::PlayerAction::PitchDown);
		} else {
			message = "右側の緑リングへ向けて、旋回してください。";
			supportText = "FIGHTER // turn left or right";
			progressText = actionProgress("旋回", progress.GetTurnCount(), requirements.turn);
			inputHint = useControllerGuide
				? "旋回: " + inputForAction(CG2::Engine::PlayerAction::TurnLeft) + "・" + inputForAction(CG2::Engine::PlayerAction::TurnRight)
				: "旋回: マウス左右 または " + inputForAction(CG2::Engine::PlayerAction::TurnLeft) + "・" + inputForAction(CG2::Engine::PlayerAction::TurnRight);
		}
		highlightX = 18.0f; highlightY = 18.0f; highlightWidth = 412.0f; highlightHeight = guideHeight + 12.0f;
		break;
	case TutorialPhase::Gerwalk:
		step = 2;
		title = "ガウォーク機動訓練";
		if (!player || player->GetCurrentMode() != PlayerMode::Gerwalk) {
			message = "ガウォーク形態へ変形してください。";
			supportText = "GERWALK // transform for hover control";
			progressText = actionProgress("形態", 0, 1);
			inputHint = "ガウォークへ変形: " + inputForAction(CG2::Engine::PlayerAction::TransformGerwalk);
		} else if (progress.GetGerwalkHoverCount() < requirements.gerwalkHover) {
			message = "頭上の緑リングまで上昇し、ホバリングを練習してください。";
			supportText = "GERWALK // rise and descend";
			progressText = actionProgress("滞空移動", progress.GetGerwalkHoverCount(), requirements.gerwalkHover);
			inputHint = "上昇・下降: " + inputForAction(CG2::Engine::PlayerAction::MoveUp) + "・" + inputForAction(CG2::Engine::PlayerAction::MoveDown);
		} else {
			message = "横の緑リングへ移動して、ストレイフを練習してください。";
			supportText = "GERWALK // strafe left and right";
			progressText = actionProgress("横移動", progress.GetGerwalkStrafeCount(), requirements.gerwalkStrafe);
			inputHint = "横移動: " + inputForAction(CG2::Engine::PlayerAction::DodgeLeft) + "・" + inputForAction(CG2::Engine::PlayerAction::DodgeRight);
		}
		highlightX = 18.0f; highlightY = 18.0f; highlightWidth = 412.0f; highlightHeight = guideHeight + 12.0f;
		break;
	case TutorialPhase::LockOn:
		step = 3;
		title = "攻撃フェーズ：ロックオン";
		message = "照準内の訓練標的を、規定回数ロックしてください。";
		supportText = "Press lock once to select a target. Press release to cancel it.";
		progressText = actionProgress("ロック", progress.GetLockCount(), requirements.lockOn);
		inputHint = "自動ロック: " + inputForAction(CG2::Engine::PlayerAction::LockToggle) +
			"  /  対象変更: " + inputForAction(CG2::Engine::PlayerAction::LockRelease);
		break;
	case TutorialPhase::NormalFire:
		step = 3;
		title = "攻撃フェーズ：ガウォーク主砲";
		message = "ガウォークのまま、ロックした訓練標的へ主砲を撃ってください。";
		supportText = "";
		progressText = actionProgress("主砲発射", progress.GetNormalShotsFired(), requirements.normalShots);
		inputHint = "主砲発射: " + inputForAction(CG2::Engine::PlayerAction::NormalFire);
		highlightX = screenWidth - 445.0f; highlightY = screenHeight - 355.0f; highlightWidth = 430.0f; highlightHeight = 160.0f;
		break;
	case TutorialPhase::MultiLock:
		step = 3;
		title = "攻撃フェーズ：複数ロック";
		if (progress.GetFighterTransformCount() < requirements.fighterTransform) {
			message = "ファイター形態へ変形してください。";
			supportText = "FIGHTER // enable multi-lock missiles";
			progressText = actionProgress("ファイターへ変形", progress.GetFighterTransformCount(), requirements.fighterTransform);
			inputHint = "ファイターへ変形: " + inputForAction(CG2::Engine::PlayerAction::TransformFighter);
		} else {
			message = "標的を複数ロックし、ホーミングミサイルを発射してください。";
			supportText = "FIGHTER // hold to lock, release to fire";
			progressText = actionProgress("ミサイル発射", progress.GetHomingLaunches(), requirements.homingLaunches);
			inputHint = "ホーミング: " + inputForAction(CG2::Engine::PlayerAction::HomingFire) + " を長押し→離す";
		}
		highlightX = screenWidth - 445.0f; highlightY = screenHeight - 190.0f; highlightWidth = 430.0f; highlightHeight = 160.0f;
		break;
	case TutorialPhase::Song:
		step = 3;
		title = "攻撃支援：ソングシステム";
		message = "歌で弾薬を補給し、戦闘能力を高めてください。";
		supportText = "SONG // refill ammunition and empower flight";
		progressText = actionProgress("ソング発動", progress.GetSongActivations(), requirements.songActivations);
		inputHint = "ソング発動: " + inputForAction(CG2::Engine::PlayerAction::Song);
		break;
	case TutorialPhase::SongDuration:
		step = 3;
		title = "ソングシステム：効果中";
		message = "訓練標的が出現しました。歌の効果中に自由に攻撃してください。";
		supportText = "SONG ACTIVE // unlimited ammunition enabled";
		progressText = "歌の効果終了後、必殺技訓練へ進みます";
		inputHint = "主砲・ホーミングで訓練標的を攻撃";
		break;
	case TutorialPhase::SpecialAttack:
		step = 3;
		title = "攻撃支援：必殺技";
		message = "訓練標的へ必殺技を発動してください。";
		supportText = "SPECIAL // launch a focused multi-target barrage";
		progressText = actionProgress("必殺技発動", progress.GetSpecialAttackActivations(), requirements.specialAttackActivations);
		inputHint = "必殺技: " + inputForAction(CG2::Engine::PlayerAction::SpecialAttack);
		break;
	case TutorialPhase::SpecialAttackDuration:
		step = 3;
		title = "必殺技：攻撃中";
		message = "新しい訓練標的へ必殺技を展開しています。";
		supportText = "SPECIAL ACTIVE // target barrage in progress";
		progressText = "攻撃終了後、ゴールリングが出現します";
		inputHint = "必殺技の攻撃が完了するまで待機";
		break;
	case TutorialPhase::Combat:
		step = 3;
		title = "攻撃フェーズ：標的を殲滅";
		message = "残った訓練標的をすべて撃破してください。";
		supportText = "Destroy every training target to unlock the simulation exit";
		progressText = "残存訓練標的  " + std::to_string(remainingEnemyCount) + " 機";
		inputHint = "主砲・ホーミングミサイルで標的を撃破";
		break;
	case TutorialPhase::Navigation:
		step = 3;
		title = "チュートリアル完了まであと少し！";
		message = "矢印をたどり、マップ中央の青いリングの中へ飛び込んでください。";
		supportText = "Follow the GOAL arrow and fly through the blue ring at the map centre";
		if (goalMarker.IsActive() && player) {
			const int distance = static_cast<int>(CG2::Engine::MyMath::Length(SubtractVector3(goalMarker.GetPosition(), player->GetPosition())));
			progressText = "中央の青いリングまで  " + std::to_string(distance) + " m";
		} else {
			progressText = "目標地点  到達";
		}
		inputHint = "GOAL矢印の方向へ飛行  →  青いリングを通過";
		break;
	case TutorialPhase::Complete:
		step = 3;
		title = "シミュレーション完了";
		message = "すべての訓練を達成しました。";
		supportText = "All training objectives complete";
		progressText = "システムオンライン";
		inputHint = useControllerGuide ? "A: 続行" : "ENTER: 続行";
		break;
	case TutorialPhase::Disabled:
		return;
	}
	if (isTransitionFeedbackActive) {
		title = "TRAINING CLEAR";
		message = "OK!  次の訓練を準備しています。";
		supportText = "";
		progressText = "達成";
		progressRatio = 1.0f;
		inputHint = "次の指示を確認してください";
	}

	const float pulse = 0.72f + 0.28f * std::sin(static_cast<float>(controller.GetPhaseFrames()) * 0.12f);
	const ImU32 cyan = IM_COL32(76, 232, 255, static_cast<int>(255.0f * pulse));
	const ImU32 softCyan = IM_COL32(76, 232, 255, 74);
	if (highlightWidth > 0.0f && highlightHeight > 0.0f) {
		drawList->AddRectFilled(toGameView(highlightX - 5.0f, highlightY - 5.0f),
			toGameView(highlightX + highlightWidth + 5.0f, highlightY + highlightHeight + 5.0f), softCyan, 7.0f);
		drawList->AddRect(toGameView(highlightX, highlightY),
			toGameView(highlightX + highlightWidth, highlightY + highlightHeight), cyan, 6.0f, 2.0f * scale, 0);
	}

	// 前方の視界を優先し、上端へ寄せたコンパクトな帯にする。
	const float panelWidth = (std::min)(620.0f, (std::max)(340.0f, screenWidth - 80.0f));
	const float panelHeight = 184.0f;
	const float panelX = (screenWidth - panelWidth) * 0.5f;
	const float panelY = 22.0f;
	drawList->AddRectFilled(toGameView(panelX, panelY), toGameView(panelX + panelWidth, panelY + panelHeight),
		IM_COL32(3, 14, 31, 232), 7.0f);
	drawList->AddRect(toGameView(panelX, panelY), toGameView(panelX + panelWidth, panelY + panelHeight),
		IM_COL32(65, 185, 220, 230), 7.0f, 1.5f * scale, 0);
	drawList->AddRectFilled(toGameView(panelX, panelY), toGameView(panelX + panelWidth, panelY + 29.0f),
		IM_COL32(8, 56, 84, 238), 7.0f);
	drawList->AddLine(toGameView(panelX + 14.0f, panelY + 30.0f), toGameView(panelX + panelWidth - 14.0f, panelY + 30.0f),
		cyan, 1.0f * scale);

	const std::string header = "操縦支援 // フェーズ " + std::to_string(step) + "/3";
	drawList->AddText(nullptr, 15.0f * scale, toGameView(panelX + 16.0f, panelY + 7.0f),
		IM_COL32(176, 236, 255, 255), header.c_str());
	const ImU32 titleColor = isTransitionFeedbackActive ? IM_COL32(130, 255, 166, 255) : cyan;
	drawList->AddText(nullptr, 21.0f * scale, toGameView(panelX + 16.0f, panelY + 40.0f), titleColor, title);
	drawList->AddText(nullptr, 16.0f * scale, toGameView(panelX + 16.0f, panelY + 67.0f),
		IM_COL32(221, 240, 248, 255), message);
	drawList->AddText(nullptr, 16.0f * scale, toGameView(panelX + 16.0f, panelY + 91.0f),
		IM_COL32(193, 245, 255, 255), progressText.c_str());
	if (progressRatio >= 0.0f) {
		const float barX = panelX + 16.0f;
		const float barY = panelY + 112.0f;
		const float barWidth = panelWidth - 32.0f;
		drawList->AddRectFilled(toGameView(barX, barY), toGameView(barX + barWidth, barY + 9.0f),
			IM_COL32(8, 39, 58, 255), 3.0f);
		drawList->AddRectFilled(toGameView(barX, barY), toGameView(barX + barWidth * progressRatio, barY + 9.0f),
			isTransitionFeedbackActive ? IM_COL32(85, 240, 134, 255) : IM_COL32(68, 226, 255, 255), 3.0f);
		drawList->AddRect(toGameView(barX, barY), toGameView(barX + barWidth, barY + 9.0f),
			IM_COL32(116, 242, 255, 230), 3.0f, 1.0f * scale, 0);
	}

	// 操作名とキーを同じ大きさで一行に埋めず、キーキャップとして独立させて即読できるようにする。
	const float keycapX = panelX + 16.0f;
	const float keycapY = panelY + 140.0f;
	const float keycapWidth = panelWidth - 32.0f;
	drawList->AddText(nullptr, 11.0f * scale, toGameView(keycapX, keycapY - 15.0f),
		IM_COL32(255, 226, 112, 255), "次に押すキー / BUTTON");
	drawList->AddRectFilled(toGameView(keycapX, keycapY), toGameView(keycapX + keycapWidth, keycapY + 32.0f),
		IM_COL32(8, 53, 78, 255), 5.0f);
	drawList->AddRect(toGameView(keycapX, keycapY), toGameView(keycapX + keycapWidth, keycapY + 32.0f),
		IM_COL32(255, 226, 112, 255), 5.0f, 2.0f * scale, 0);
	const ImVec2 inputSize = ImGui::CalcTextSize(inputHint.c_str());
	const float inputTextWidth = inputSize.x * 19.0f / (std::max)(ImGui::GetFontSize(), 1.0f);
	drawList->AddText(nullptr, 19.0f * scale,
		toGameView(keycapX + (keycapWidth - inputTextWidth) * 0.5f, keycapY + 6.0f),
		IM_COL32(255, 247, 202, 255), inputHint.c_str());
	drawList->AddText(nullptr, 12.0f * scale, toGameView(panelX + panelWidth - 97.0f, panelY + 9.0f),
		IM_COL32(130, 178, 195, 225), "F8: SKIP");

	// 最終目標は、リングが画面外にあっても方向を失わないように常時ナビゲーション
	// 矢印を出す。画面内ではリングの上、画面外では画面端に GOAL を固定する。
	if ((controller.GetPhase() == TutorialPhase::Navigation || goalMarker.IsTrainingCheckpointActive()) &&
		goalMarker.IsActive() && player) {
		const Vector3 toGoal = SubtractVector3(goalMarker.GetPosition(), player->GetPosition());
		const Vector3 forward = NormalizeOrVector3(player->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
		const Vector3 right = NormalizeOrVector3({ forward.z, 0.0f, -forward.x }, { 1.0f, 0.0f, 0.0f });
		float directionX = CG2::Engine::MyMath::Dot(toGoal, right);
		float directionY = -CG2::Engine::MyMath::Dot(toGoal, forward);
		const float directionLength = std::sqrt(directionX * directionX + directionY * directionY);
		if (directionLength > 0.001f) {
			directionX /= directionLength;
			directionY /= directionLength;
		} else {
			directionX = 0.0f;
			directionY = -1.0f;
		}

		float indicatorX = screenWidth * 0.5f + directionX * screenWidth * 0.38f;
		float indicatorY = screenHeight * 0.5f + directionY * screenHeight * 0.32f;
		bool goalIsOnScreen = false;
		if (navigationCamera) {
			const Vector3 goalScreen = CG2::Engine::MyMath::WorldToScreen(
				goalMarker.GetPosition(), navigationCamera->GetViewProjectionMatrix(), screenWidth, screenHeight);
			goalIsOnScreen = goalScreen.z >= 0.0f && goalScreen.z <= 1.0f &&
				goalScreen.x >= 42.0f && goalScreen.x <= screenWidth - 42.0f &&
				goalScreen.y >= 72.0f && goalScreen.y <= screenHeight - 42.0f;
			if (goalIsOnScreen) {
				indicatorX = goalScreen.x;
				indicatorY = goalScreen.y - 54.0f;
				directionX = 0.0f;
				directionY = 1.0f;
			}
		}

		indicatorX = std::clamp(indicatorX, 48.0f, screenWidth - 48.0f);
		indicatorY = std::clamp(indicatorY, 64.0f, screenHeight - 48.0f);
		const float arrowPulse = 0.82f + 0.18f * std::sin(static_cast<float>(controller.GetPhaseFrames()) * 0.18f);
		const float arrowSize = 25.0f * arrowPulse;
		const float perpendicularX = -directionY;
		const float perpendicularY = directionX;
		const ImVec2 tip = toGameView(indicatorX + directionX * arrowSize, indicatorY + directionY * arrowSize);
		const ImVec2 left = toGameView(indicatorX - directionX * arrowSize * 0.55f + perpendicularX * arrowSize * 0.62f,
			indicatorY - directionY * arrowSize * 0.55f + perpendicularY * arrowSize * 0.62f);
		const ImVec2 rightPoint = toGameView(indicatorX - directionX * arrowSize * 0.55f - perpendicularX * arrowSize * 0.62f,
			indicatorY - directionY * arrowSize * 0.55f - perpendicularY * arrowSize * 0.62f);
		const ImU32 goalColor = IM_COL32(74, 238, 255, static_cast<int>(255.0f * arrowPulse));
		drawList->AddCircleFilled(toGameView(indicatorX, indicatorY), 34.0f * scale, IM_COL32(3, 40, 68, 205), 28);
		drawList->AddCircle(toGameView(indicatorX, indicatorY), 34.0f * scale, goalColor, 28, 2.5f * scale);
		drawList->AddTriangleFilled(tip, left, rightPoint, goalColor);
		const char* goalLabel = controller.GetPhase() == TutorialPhase::Navigation
			? (goalIsOnScreen ? "GOAL  ↓" : "GOAL")
			: (goalIsOnScreen ? "RING  ↓" : "RING");
		const ImVec2 labelSize = ImGui::CalcTextSize(goalLabel);
		drawList->AddText(nullptr, 15.0f * scale,
			toGameView(indicatorX - labelSize.x * 0.5f, indicatorY - 58.0f),
			IM_COL32(220, 253, 255, 255), goalLabel);
	}
#else
	(void)screenWidth;
	(void)screenHeight;
	(void)controller;
	(void)progress;
	(void)requirements;
	(void)goalMarker;
	(void)player;
	(void)navigationCamera;
	(void)remainingEnemyCount;
#endif
}
