#include "SimulationManager.h"
#include "SimulationSceneJsonEditor.h"
#include "SimulationActionLibrary.h"
#include "SimulationBossEditor.h"
#include "BossSpawnController.h"
#include "EnemyFactory.h"
#include "Game/enemy/JammerEnemy.h"
#include "MissilePresetManager.h"
#include "LockOnManager.h"
#include "GamePlayScene.h"
#include "GamePlaySceneHelpers.h"
#include <externals/imgui/imgui.h>
#include <fstream>
#include "engine/Input/Input.h"
#include "engine/math/MyMath.h"
#include "engine/Camera/FlyCamera.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <Windows.h>
#include <shellapi.h>

namespace {
std::filesystem::path FindProjectRoot() {
	wchar_t modulePath[MAX_PATH] = {};
	if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
		return {};
	}

	std::filesystem::path current = std::filesystem::path(modulePath).parent_path();
	while (!current.empty()) {
		if (std::filesystem::exists(current / "project" / "CG2.sln") &&
			std::filesystem::exists(current / "tools" / "package_release.ps1")) {
			return current;
		}
		const std::filesystem::path parent = current.parent_path();
		if (parent == current) {
			break;
		}
		current = parent;
	}
	return {};
}

std::filesystem::path GetExecutablePackageZipPath() {
	const std::filesystem::path projectRoot = FindProjectRoot();
	return projectRoot.empty() ? std::filesystem::path{} :
		projectRoot / "generated" / "packages" / "ValkyrieStrike_Playable-Release.zip";
}

bool LaunchExecutablePackageCreation(bool skipBuild, bool includeDemoPlay, HANDLE& processHandle) {
	const std::filesystem::path projectRoot = FindProjectRoot();
	if (projectRoot.empty()) {
		return false;
	}

	const std::filesystem::path scriptPath = projectRoot / "tools" / "package_release.ps1";
	std::wstring parameters = L"-NoProfile -ExecutionPolicy Bypass -File \"" + scriptPath.wstring() +
		L"\" -Configuration Release";
	if (skipBuild) {
		parameters += L" -SkipBuild";
	}
	if (includeDemoPlay) {
		parameters += L" -IncludeDemoPlay";
	}
	SHELLEXECUTEINFOW executeInfo{};
	executeInfo.cbSize = sizeof(executeInfo);
	executeInfo.fMask = SEE_MASK_NOCLOSEPROCESS;
	executeInfo.lpVerb = L"open";
	executeInfo.lpFile = L"powershell.exe";
	executeInfo.lpParameters = parameters.c_str();
	executeInfo.lpDirectory = projectRoot.c_str();
	executeInfo.nShow = SW_SHOWNORMAL;
	if (!ShellExecuteExW(&executeInfo) || executeInfo.hProcess == nullptr) {
		return false;
	}

	processHandle = executeInfo.hProcess;
	return true;
}

void UpdateExecutablePackageStatus(HANDLE& processHandle, const std::filesystem::path& zipPath,
	std::string& packageMessage) {
	if (processHandle == nullptr || WaitForSingleObject(processHandle, 0) == WAIT_TIMEOUT) {
		return;
	}

	DWORD exitCode = 1;
	GetExitCodeProcess(processHandle, &exitCode);
	CloseHandle(processHandle);
	processHandle = nullptr;
	packageMessage = exitCode == 0 && std::filesystem::exists(zipPath)
		? "ZIP作成が完成しました！ generated/packages/ValkyrieStrike_Playable-Release.zip"
		: "ZIP作成に失敗しました。PowerShellのエラー内容を確認してください。";
}

bool IsCurrentExecutableReleaseBuild() {
	wchar_t modulePath[MAX_PATH] = {};
	if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
		return false;
	}
	const std::filesystem::path projectRoot = FindProjectRoot();
	if (projectRoot.empty()) {
		return false;
	}
	const std::filesystem::path releaseExe = projectRoot / "generated" / "outputs" / "Release" / "ValkyrieStrike.exe";
	return std::filesystem::path(modulePath).lexically_normal() == releaseExe.lexically_normal();
}

}

SimulationManager::SimulationManager(GamePlayScene* scene, ContextFactories factories) : contexts_(std::move(factories)), scene_(scene) {
	RefreshActionAnimationsList();
}



void SimulationManager::StartDebugTestArena() const {
	if (scene_) scene_->StartShieldTestArena();
}

void SimulationManager::StartJammingTestArena() const {
#ifdef ENABLE_IMGUI
	if (!scene_ || !scene_->GetPlayer() || !scene_->GetEditorUI()) return;
	scene_->StartJammingArena();
	simulationPlaybackMode_ = 1;
	jammingTestMessage_ = "ジャミングテスト開始。敵は静止し、予兆→磁場→待機を繰り返します。範囲内／範囲外ボタンで妨害と残り時間を確認できます。";
#endif
}

void SimulationManager::DrawJammingControls() const {
#ifdef ENABLE_IMGUI
	if (!scene_ || !scene_->GetEditorUI() || !ImGui::CollapsingHeader("ジャミング敵の調整・テスト", ImGuiTreeNodeFlags_DefaultOpen)) return;
	ImGui::PushID("JammingTest");
	GameplayBalanceSettings balance = scene_->GetGameplayBalanceSettings();
	bool changed = ImGui::SliderFloat("磁場の最大半径", &balance.jammerFieldRadius, 5.0f, 300.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
	bool saveAfterEdit = ImGui::IsItemDeactivatedAfterEdit();
	changed |= ImGui::SliderFloat("予兆の最大半径", &balance.jammerChargeRadius, 0.1f, balance.jammerFieldRadius, "%.1f", ImGuiSliderFlags_AlwaysClamp);
	saveAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
	if (changed) scene_->ApplyEditorBalanceSettings(balance);
	ImGui::TextDisabled("予兆は指定半径の1/3から拡大します。磁場を小さくすると予兆の上限も自動調整します。");
	ImGui::TextDisabled("判定と見た目へ即時反映。ドラッグ終了時にゲームバランス設定へ保存します。");
	const bool saveButton = ImGui::Button("ジャミング範囲を保存");
	if (saveAfterEdit || saveButton) {
		jammingTestMessage_ = scene_->SaveGameplayBalanceSettings()
			? "ジャミング範囲を保存しました。" : "ジャミング範囲を保存できませんでした。";
	}
	ImGui::SameLine();
	if (ImGui::Button("保存値を読み込む")) jammingTestMessage_ = scene_->LoadGameplayBalanceSettings()
		? "保存した範囲を反映しました。" : "設定を読み込めませんでした。";
	ImGui::TextDisabled("保存先: resources/gameplay_balance_settings.json");
	if (ImGui::Button("ジャミングのテストステージを開始")) StartJammingTestArena();
	ImGui::TextWrapped("実行時の敵をテスト用1体へ置き換えます。ステージJSONは変更しません。プレイヤーはガウォーク、敵は静止で開始します。");
	JammerEnemy* jammer = scene_->FindJammingTestEnemy();
	if (jammer && scene_->IsDebugTestArenaMode()) {
		const auto phase = jammer->GetJammingPhase();
		const char* phaseName = phase == JammingWeaponState::Phase::Charging ? "予兆"
			: (phase == JammingWeaponState::Phase::Active ? "磁場展開中" : "再使用待ち");
		ImGui::Text("状態: %s / 現在の半径: %.1f / 最大: %.1f", phaseName, jammer->GetJammingRadius(), JammerEnemy::GetFieldRadius());
		ImGui::Text("予兆の最大半径: %.1f", JammerEnemy::GetChargeRadius());
		if (ImGui::Button("今すぐ発動（予兆から）")) jammer->BeginJammingTest();
		ImGui::SameLine();
		if (ImGui::Button(scene_->IsEditorPreviewPlaying() ? "テストを停止" : "テストを再生")) scene_->SetEditorPreviewPlaying(!scene_->IsEditorPreviewPlaying());
		if (ImGui::Button("全展開で停止して範囲を確認")) {
			jammer->PreviewFullFieldForTest();
			scene_->SetEditorPreviewPlaying(false);
		}
		if (ImGui::Button("予兆の最大サイズで停止して確認")) {
			jammer->PreviewChargeForTest();
			scene_->SetEditorPreviewPlaying(false);
		}
		ImGui::TextDisabled("停止中も半径を変更できます。妨害の判定は「テストを再生」で進みます。");
		if (scene_->GetPlayer()) {
			const auto movePlayer = [&](float distance) {
				Vector3 position = jammer->GetPosition();
				position.z -= distance;
				scene_->GetPlayer()->SetPosition(position);
				scene_->GetPlayer()->SetVelocity({0, 0, 0});
				scene_->GetPlayer()->ChangeMode(PlayerMode::Gerwalk, true);
			};
			if (ImGui::Button("範囲内へ移動")) movePlayer(JammerEnemy::GetFieldRadius() * 0.5f);
			ImGui::SameLine();
			if (ImGui::Button("範囲外へ移動")) movePlayer(JammerEnemy::GetFieldRadius() + 20.0f);
			if (ImGui::Button("プレイヤーの妨害を解除")) scene_->GetPlayer()->ClearJamming();
			const Vector3 offset = CG2::Engine::MyMath::Subtract(scene_->GetPlayer()->GetPosition(), jammer->GetPosition());
			ImGui::Text("敵との距離: %.1f / 妨害残り: %.1f秒", CG2::Engine::MyMath::Length(offset), scene_->GetPlayer()->GetJammingRemainingFrames() / 60.0f);
			ImGui::TextDisabled("範囲外へ出た後も残り3秒で解除。停止中は発動サイクルと妨害時間も止まります。");
		}
	}
	if (!jammingTestMessage_.empty()) ImGui::TextWrapped("%s", jammingTestMessage_.c_str());
	ImGui::PopID();
#endif
}

void SimulationManager::StartSpecialAttackTest() const {
#ifdef ENABLE_IMGUI
	// 静止した標的とプレイヤー視点を使い、敵AIや残っている弾に邪魔されず確認する。
	StartJammingTestArena();
	if (!scene_ || !scene_->GetPlayer()) return;
	scene_->ActivateSpecialAttackTest();
#endif
}

bool SimulationManager::SaveCurrentSimulationLayoutToSceneJson(const std::string &filePath) {
	return SimulationSceneJsonEditor::SaveCurrentLayout(filePath, contexts_.sceneJson());
}

bool SimulationManager::AddEnemySpawnToSceneJson(
	const std::string &filePath, const std::string &name, const std::string &enemyType,
	const Vector3 &position, const Vector3 &rotation) {
	return SimulationSceneJsonEditor::AddEnemySpawn(
		filePath, name, enemyType, position, rotation, contexts_.sceneJson());
}

bool SimulationManager::MoveEnemySpawnInSceneJson(const std::string &filePath, size_t sourceIndex, size_t targetIndex) {
	return SimulationSceneJsonEditor::MoveEnemySpawn(filePath, sourceIndex, targetIndex, contexts_.sceneJson());
}

void SimulationManager::RefreshSimulationActionNames() {
	SimulationActionLibrary::RefreshActionNames(
		kSimulationActionsFilePath,
		simulationActionNames_,
		selectedSimulationActionIndex_);
}

bool SimulationManager::SaveNamedSimulationAction(const std::string &filePath, const std::string &actionName) {
	return SimulationActionLibrary::SaveNamedAction(filePath, actionName, MakeActionContext());
}

bool SimulationManager::ApplySimulationAction(const std::string &filePath, const std::string &actionName) {
	return SimulationActionLibrary::ApplyAction(filePath, actionName, MakeActionContext());
}

bool SimulationManager::SaveBossThrusterSettings(const std::string& filePath) {
	if (!scene_ || !scene_->GetEditorUI()) return false;
	return scene_->GetEditorUI()->SaveBossSettings(filePath, contexts_.boss());
}

bool SimulationManager::LoadBossThrusterSettings(const std::string& filePath, bool verbose) {
	if (!scene_ || !scene_->GetEditorUI()) return false;
	return scene_->GetEditorUI()->LoadBossSettings(filePath, verbose, contexts_.boss());
}

void SimulationManager::DrawBossBattleControls() {
	if (!scene_ || !scene_->GetEditorUI()) return;
	DrawJammingControls();
	scene_->GetEditorUI()->DrawBossControls(contexts_.boss());
}

void SimulationManager::DrawSimulationScreenUI() {
#ifdef ENABLE_IMGUI
	const ImVec2 windowSize(
		static_cast<float>(CG2::Engine::WinApp::GetClientWidth()),
		static_cast<float>(CG2::Engine::WinApp::GetClientHeight()));
	float panelWidth = (windowSize.x > 560.0f) ? 520.0f : windowSize.x - 40.0f;
	if (panelWidth < 320.0f) {
		panelWidth = 320.0f;
	}
	float panelHeight = windowSize.y - 40.0f;
	if (panelHeight < 360.0f) {
		panelHeight = 360.0f;
	}
	float panelX = windowSize.x - panelWidth - 20.0f;
	if (panelX < 20.0f) {
		panelX = 20.0f;
	}
	ImGui::SetNextWindowPos(ImVec2(panelX, 20.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(panelWidth, panelHeight), ImGuiCond_FirstUseEver);

	const ImGuiWindowFlags windowFlags = 0;

	if (!ImGui::Begin("シミュレーション画面", nullptr, windowFlags)) {
		ImGui::End();
		return;
	}

	ImGui::Text("シミュレーション画面");
	ImGui::SameLine();
	if (ImGui::Button("シミュレーションを閉じる (F2)")) {
		PostQuitMessage(0);
		ImGui::End();
		return;
	}
	ImGui::SameLine();
	if (ImGui::Button("リセット")) {
		scene_->ResetEditorPreview();
	}
	ImGui::SameLine();
	if (ImGui::Button("再生")) {
		scene_->SetEditorPreviewPlaying(true);
	}
	ImGui::SameLine();
	if (ImGui::Button("停止")) {
		scene_->SetEditorPreviewPlaying(false);
	}
	ImGui::SameLine();
	ImGui::TextColored(
		scene_->IsEditorPreviewPlaying() ? ImVec4(0.0f, 1.0f, 0.3f, 1.0f) : ImVec4(1.0f, 0.65f, 0.0f, 1.0f),
		"状態: %s",
		scene_->IsEditorPreviewPlaying() ? "再生中" : "停止中");

	ImGui::Separator();
	const char *previewModes[] = { "選択中だけ確認", "全体確認" };
	ImGui::Combo("確認モード", &simulationPlaybackMode_, previewModes, IM_ARRAYSIZE(previewModes));
	if (simulationPlaybackMode_ == 0) {
		ImGui::TextDisabled("今選んでいるカテゴリだけ動きます。ミサイルはテスト発射ボタンでだけ出ます。");
	} else {
		ImGui::TextDisabled("プレイヤー・敵・ミサイルをまとめて動かして全体の流れを確認します。");
	}

	ImGui::Separator();
	ImGui::Text("カメラ: %s", scene_->IsDebugCameraActive() ? "フリーカメラ" : "プレイヤー視点");
	ImGui::SameLine();
	if (scene_->IsDebugCameraActive()) {
		if (ImGui::Button("プレイヤー視点にする (F3)")) {
			scene_->SetDebugCameraActive(false);
		}
	} else {
		if (ImGui::Button("フリーカメラに戻す (F3)")) {
			scene_->SetDebugCameraActive(true);
		}
	}

	DrawSimulationSaveControls();

	ImGui::Separator();
		const char *categories[] = { "プレイヤー", "ミサイル", "敵 & イベント", "パーティクル", "カメラ", "アニメーション編集", "操作設定" };

	// 既存の設定を、左の一覧から選択して右側で編集するレイアウトにする。
	// カテゴリごとの実際の操作処理は下の既存コードをそのまま使用する。
	ImGui::BeginChild("設定一覧", ImVec2(170.0f, 0.0f), true);
	ImGui::TextDisabled("設定一覧");
	ImGui::Separator();
	for (int categoryIndex = 0; categoryIndex < IM_ARRAYSIZE(categories); ++categoryIndex) {
		const bool isSelected = scene_->GetEditorUI()->GetCurrentSimulationTarget() == categoryIndex;
		if (ImGui::Selectable(categories[categoryIndex], isSelected, 0, ImVec2(0.0f, 32.0f))) {
			scene_->GetEditorUI()->SetCurrentSimulationTarget(categoryIndex);
		}
	}
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("設定内容", ImVec2(0.0f, 0.0f), true);
	ImGui::Text("%s の設定", categories[scene_->GetEditorUI()->GetCurrentSimulationTarget()]);
	ImGui::Separator();

	if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 0) {
		ImGui::Text("プレイヤー移動設定");
		if (scene_->GetPlayer()) {
			auto mode = scene_->GetPlayer()->GetCurrentMode();
			const char* modeName = (mode == PlayerMode::Fighter) ? "ファイター (1キー)" :
								   (mode == PlayerMode::Gerwalk) ? "ガウォーク (2キー)" : "バトロイド (3キー)";
			ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.5f, 1.0f), "現在の形態: %s", modeName);

			PlayerModeParams p = scene_->GetPlayer()->GetModeParams(mode);
			ImGui::SliderFloat("最大移動速度", &p.maxMoveSpeed, 0.01f, 1.0f);
			ImGui::SliderFloat("移動加速度", &p.moveAcceleration, 0.001f, 0.1f);
			ImGui::SliderFloat("移動減衰", &p.moveDamping, 0.1f, 1.0f);
			ImGui::SliderFloat("ピッチ回転速度", &p.pitchSpeed, 0.001f, 0.1f);
			ImGui::SliderFloat("ヨー回転速度", &p.yawSpeed, 0.001f, 0.1f);
			ImGui::SliderFloat("ロール回転速度", &p.rollSpeed, 0.001f, 0.1f);
			scene_->GetPlayer()->SetModeParams(mode, p);

			ImGui::Separator();
			ImGui::Text("アニメーションデバッグ");
			bool isDebug = scene_->GetPlayer()->IsAnimDebugActive();
			if (ImGui::Checkbox("デバッグ時間を強制", &isDebug)) {
				scene_->GetPlayer()->SetAnimDebugActive(isDebug);
			}
			if (isDebug) {
				float t = scene_->GetPlayer()->GetTargetAnimationTime();
				float duration = scene_->GetPlayer()->GetAnimationDuration();
				if (ImGui::SliderFloat("アニメーション時間 (秒)", &t, 0.0f, duration, "%.3f秒")) {
					scene_->GetPlayer()->SetTargetAnimationTime(t);
				}
				ImGui::Text("対応フレーム (24fps換算): %.1f", t * 24.0f);
			} else {
				ImGui::Text("アニメーション時間: %.3f秒 (目標: %.3f秒)", scene_->GetPlayer()->GetAnimationTime(), scene_->GetPlayer()->GetTargetAnimationTime());
			}
		} else {
			ImGui::Text("プレイヤーが初期化されていません。");
		}
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 1) {
		scene_->DrawMissileSettings();
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 2) {
		DrawJammingControls();
		ImGui::Text("=== 敵の出現とルート ===");
		ImGui::Text("Lock-on: %s", scene_->HasLockedEnemy() ? "LOCKED" : "NONE");
		ImGui::Text("Tab: ターゲットロック / X: ロック解除 / F2: シミュレーションを閉じる");
		ImGui::Separator();
		ImGui::Text("=== ボス戦テスト / ボス調整 ===");
		Vector3 bossPosition = scene_->GetEditorUI()->GetBossBattlePosition();
		if (ImGui::DragFloat3("ボス出現座標 (X,Y,Z)", &bossPosition.x, 0.25f, -100.0f, 100.0f, "%.2f")) {
			scene_->GetEditorUI()->SetBossBattlePosition(bossPosition);
		}
		ImGui::SameLine();
		if (ImGui::Button("座標を保存##simQuickSaveBossPos")) {
			SaveBossThrusterSettings("resources/boss_thruster_settings.json");
		}

		auto findActiveBoss = [this]() { return scene_->FindEditorBoss(); };

		Boss* activeBoss = findActiveBoss();
		if (ImGui::Button("この位置でボス戦を開始")) {
			scene_->StartEditorBossBattle();
			scene_->GetEditorUI()->SetBossTuningMessage("ボス戦を開始しました。再生中のまま砲台とスラスターを調整できます。");
			activeBoss = findActiveBoss();
		}
		ImGui::SameLine();
		if (ImGui::Button("現在のボス位置を取得") && activeBoss) {
			const Vector3 position = activeBoss->GetPosition();
			scene_->GetEditorUI()->SetBossBattlePosition(position);
		}

		if (activeBoss) {
			if (ImGui::Button("設定した座標へボスを移動")) {
				activeBoss->SetPosition(scene_->GetEditorUI()->GetBossBattlePosition());
				activeBoss->UpdateModel();
			}
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.25f, 1.0f, 0.45f, 1.0f), "ボス出現中  HP: %d/%d", activeBoss->GetHP(), activeBoss->GetMaxHP());
		} else {
			ImGui::TextDisabled("ボスはまだ出現していません。開始ボタンで設定を反映します。");
		}

		Boss::Tuning tuning = scene_->GetEditorUI()->GetBossTuning();
		bool bossTuningChanged = false;
		if (ImGui::CollapsingHeader("砲台の回転・スライド", ImGuiTreeNodeFlags_DefaultOpen)) {
			bossTuningChanged |= ImGui::Checkbox("主砲の横追尾 (ヨー)", &tuning.mainTurretYawTracking);
			bossTuningChanged |= ImGui::Checkbox("主砲の縦追尾 (ピッチ)", &tuning.mainTurretPitchTracking);
			bossTuningChanged |= ImGui::SliderFloat("主砲 横追尾の速さ", &tuning.mainTurretYawFollow, 0.0f, 0.35f, "%.3f");
			bossTuningChanged |= ImGui::SliderFloat("主砲 縦追尾の速さ", &tuning.mainTurretPitchFollow, 0.0f, 0.35f, "%.3f");
			bossTuningChanged |= ImGui::SliderFloat("主砲 最大仰角", &tuning.mainTurretMaxPitch, 0.0f, 1.20f, "%.2f rad");

			ImGui::TextDisabled("艦首の左右2砲台: 横回転なし、ピッチ（上下回転）だけで照準します。中央砲・主砲は従来どおり横回転します。");
		}

		if (ImGui::CollapsingHeader("後部スラスター", ImGuiTreeNodeFlags_DefaultOpen)) {
			bossTuningChanged |= ImGui::SliderInt("スラスター数", &tuning.rearThrusterCount, 0, 12);
			bossTuningChanged |= ImGui::DragFloat3("スラスター位置補正", &tuning.rearThrusterOffset.x, 0.02f, -2.0f, 2.0f, "%.2f");
			bossTuningChanged |= ImGui::SliderFloat("スラスター間隔", &tuning.rearThrusterSpacing, 0.05f, 1.20f, "%.2f");
			bossTuningChanged |= ImGui::SliderFloat("炎の太さ", &tuning.rearThrusterRadius, 0.02f, 1.20f, "%.2f");
			bossTuningChanged |= ImGui::SliderFloat("炎の長さ", &tuning.rearThrusterLength, 0.05f, 6.00f, "%.2f");
			bossTuningChanged |= ImGui::SliderFloat("炎の明るさ", &tuning.rearThrusterBrightness, 0.0f, 2.50f, "%.2f");
			bossTuningChanged |= ImGui::SliderFloat("根元フレア半径", &tuning.rearThrusterFlareRadius, 0.02f, 1.50f, "%.2f");
			ImGui::TextDisabled("追加したスラスターは、後部の矩形パネル中心を基準に横方向へ等間隔で並びます。");
		}

		if (ImGui::CollapsingHeader("側面シールド", ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* shieldVisualStyles[] = { "六角形（既存）", "発光膜（ピンポイントバリア風）" };
			bossTuningChanged |= ImGui::Combo("シールド外観", &tuning.sideShieldVisualStyle,
				shieldVisualStyles, IM_ARRAYSIZE(shieldVisualStyles));
			const char* shieldCollisionModes[] = { "現行: 広い簡易領域", "推奨: 円弧シェル詳細判定" };
			bossTuningChanged |= ImGui::Combo("シールド当たり判定", &tuning.sideShieldCollisionMode,
				shieldCollisionModes, IM_ARRAYSIZE(shieldCollisionModes));
			bossTuningChanged |= ImGui::SliderFloat("シールド不透明度", &tuning.sideShieldOpacity, 0.05f, 1.0f, "%.2f");
			ImGui::TextDisabled("変更は出現中のボスへ即時反映され、保存ボタンで次回以降も維持されます。");
		}

		if (bossTuningChanged) {
			scene_->GetEditorUI()->SetBossTuning(tuning);
			if (activeBoss) {
				activeBoss->SetTuning(tuning);
				activeBoss->UpdateModel();
				scene_->GetEditorUI()->SetBossTuningMessage("出現中のボスへ設定を反映しました。");
			} else {
				scene_->GetEditorUI()->SetBossTuningMessage("設定しました。次にボス戦を開始したとき反映されます。");
			}
		}
		if (!scene_->GetEditorUI()->GetBossTuningMessage().empty()) ImGui::TextWrapped("%s", scene_->GetEditorUI()->GetBossTuningMessage().c_str());
		if (ImGui::Button("ボスの位置・設定を保存##bossSim")) {
			SaveBossThrusterSettings("resources/boss_thruster_settings.json");
		}
		ImGui::SameLine();
		if (ImGui::Button("保存したボスの位置・設定を読み込む##bossSim")) {
			LoadBossThrusterSettings("resources/boss_thruster_settings.json");
		}
		ImGui::TextDisabled("保存先: resources/boss_thruster_settings.json");

		ImGui::DragFloat3("出現座標 (X,Y,Z)", newEnemyPos, 1.0f);

		if (ImGui::Button("敵を生成する！")) {
			scene_->SpawnEditorEnemy({ newEnemyPos[0], newEnemyPos[1], newEnemyPos[2] });
		}

		ImGui::Separator();
		ImGui::Text("敵のリスト (総数: %d)", static_cast<int>(scene_->GetEditorEnemies().size()));
		int index = 0;
		for (const auto &enemy : scene_->GetEditorEnemies()) {
			Vector3 pos = enemy->GetPosition();
			ImGui::Text("[%d] 位置: (%.2f, %.2f, %.2f)", index, pos.x, pos.y, pos.z);
			++index;
		}

		ImGui::Separator();
		ImGui::Text("イベントツール（増援設定）");
		static int selectedTrigger = 0;
		static int selectedTarget = 0;
		static int eventDelay = 60;
		std::vector<const char *> enemyNames;
		for (const auto &spawn : scene_->GetEditorSpawns()) {
			enemyNames.push_back(spawn.name.c_str());
		}

		if (!enemyNames.empty()) {
			if (selectedTrigger >= static_cast<int>(enemyNames.size())) {
				selectedTrigger = 0;
			}
			if (selectedTarget >= static_cast<int>(enemyNames.size())) {
				selectedTarget = 0;
			}

			ImGui::Combo("トリガーとなる敵", &selectedTrigger, enemyNames.data(), static_cast<int>(enemyNames.size()));
			ImGui::Combo("出現する敵(ターゲット)", &selectedTarget, enemyNames.data(), static_cast<int>(enemyNames.size()));
			ImGui::DragInt("出現までのディレイ(フレーム)", &eventDelay, 1, 0, 600);

			if (ImGui::Button("イベントを追加")) {
				scene_->AddEditorReinforcement(selectedTrigger, selectedTarget, eventDelay);
			}
			ImGui::SameLine();
			if (ImGui::Button("イベントを保存")) {
				scene_->SaveEditorEvents();
			}

			for (size_t i = 0; i < scene_->GetEditorEvents().GetEvents().size(); ++i) {
				const auto &event = scene_->GetEditorEvents().GetEvents()[i];
				ImGui::Text("[%d] %s が死んだら %d F後に %s が出現",
					static_cast<int>(i),
					event.triggerEnemyName.c_str(),
					event.delayFrames,
					event.targetEnemyName.c_str());
				ImGui::SameLine();
				if (ImGui::Button(("削除##event" + std::to_string(i)).c_str())) {
					scene_->RemoveEditorEvent(i);
					break;
				}
			}
		} else {
			ImGui::Text("敵の出現データがありません。");
		}
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 3) {
		ImGui::Text("=== GPUパーティクル ===");
		bool gpuChanged = false;
		if (scene_->GetEditorParticles()) {
			if (scene_->GetEditorParticles()->HasGpuEmitter()) {
				auto settings = scene_->GetEditorParticles()->GetEmitterSettings();
				if (ImGui::DragFloat3("位置", &settings.position.x, 0.01f)) gpuChanged = true;
				if (ImGui::DragFloat("射出半径", &settings.radius, 0.01f, 0.0f)) gpuChanged = true;
				if (ImGui::DragInt("射出数", &settings.count, 1, 0, 1000)) gpuChanged = true;
				if (ImGui::DragFloat("射出間隔", &settings.frequency, 0.01f, 0.01f, 10.0f)) gpuChanged = true;
				if (gpuChanged) scene_->GetEditorParticles()->SetEmitterSettings(settings);
			}
			if (ImGui::Button("GPUパーティクルを再初期化") || gpuChanged) {
				scene_->GetEditorParticles()->RequestGpuInitialize();
			}
		}

		ImGui::Separator();
		ImGui::Text("=== 爆発パーティクル ===");
		if (scene_->GetEditorExplosions()) {
			auto config = scene_->GetEditorExplosions()->GetConfig();
			const char *destructionParticleTypes[] = {
				"炎 → 煙（推奨）", "火球", "煙雲", "火花"
			};
			config.destructionParticleType = (std::clamp)(config.destructionParticleType, 0, IM_ARRAYSIZE(destructionParticleTypes) - 1);
			ImGui::Combo("撃破パーティクル", &config.destructionParticleType,
				destructionParticleTypes, IM_ARRAYSIZE(destructionParticleTypes));
			ImGui::TextDisabled("撃破時に使うパーティクルの種類を選択します。");
			ImGui::DragInt("発生数", &config.count, 1, 0, 1000);
			ImGui::ColorEdit4("カラー", config.color);
			if (config.destructionParticleType == static_cast<int>(CG2::Engine::ExplosionManager::DestructionParticleType::FlameToSmoke)) {
				ImGui::ColorEdit4("煙カラー", config.smokeColor);
				ImGui::DragFloat("煙への変化開始", &config.flameToSmokeTransition, 0.01f, 0.0f, 0.95f);
				ImGui::DragFloat("最終スケール倍率", &config.flameToSmokeScale, 0.05f, 1.0f, 8.0f);
			}
			ImGui::DragFloat("速度", &config.speed, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("速度ばらつき", &config.speedVariance, 0.01f, 0.0f, 5.0f);
			ImGui::DragFloat("スケール", &config.scale, 0.001f, 0.0f, 5.0f);
			ImGui::DragFloat("スケールばらつき", &config.scaleVariance, 0.001f, 0.0f, 2.0f);
			ImGui::DragFloat("最小寿命", &config.lifeTimeMin, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("最大寿命", &config.lifeTimeMax, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("位置ばらつき", &config.posVariance, 0.01f, 0.0f, 5.0f);
			if (ImGui::Button("設定をJSONに保存")) {
				scene_->GetEditorExplosions()->SetConfig(config);
				scene_->GetEditorExplosions()->SaveToJson("resources/explosionConfig.json");
			}
			ImGui::SameLine();
			if (ImGui::Button("設定をJSONから読込")) {
				scene_->GetEditorExplosions()->LoadFromJson("resources/explosionConfig.json");
				config = scene_->GetEditorExplosions()->GetConfig();
			}
			scene_->GetEditorExplosions()->SetConfig(config);
		}
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 4) {
		ImGui::Text("カメラ設定");
		if (scene_->IsDebugCameraActive()) {
			ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.3f, 1.0f), "[フリーカメラ アクティブ]");
			if (ImGui::Button("プレイヤー視点にする")) {
				scene_->SetDebugCameraActive(false);
			}
			float moveSpeed = scene_->GetDebugFlyCamera()->GetMoveSpeed();
			float rotateSpeed = scene_->GetDebugFlyCamera()->GetRotateSpeed();
			float sensitivity = scene_->GetDebugFlyCamera()->GetMouseSensitivity();
			float scrollSpeed = scene_->GetDebugFlyCamera()->GetScrollSpeed();
			float panSpeed = scene_->GetDebugFlyCamera()->GetPanSpeed();
			if (ImGui::DragFloat("移動速度 (WASD)##fly", &moveSpeed, 0.01f, 0.01f, 20.0f)) scene_->GetDebugFlyCamera()->SetMoveSpeed(moveSpeed);
			if (ImGui::DragFloat("回転感度 (マウス右)##fly", &sensitivity, 0.0001f, 0.0001f, 0.05f, "%.4f")) scene_->GetDebugFlyCamera()->SetMouseSensitivity(sensitivity);
			if (ImGui::Button("ステージ全体を表示")) {
				scene_->ResetDebugCameraToStageOverview();
			}
		scene_->GetDebugFlyCamera()->SetRotateSpeed(rotateSpeed);

			Vector3 flyPos = scene_->GetDebugFlyCamera()->GetTranslate();
			float flyPosArr[3] = { flyPos.x, flyPos.y, flyPos.z };
			if (ImGui::DragFloat3("カメラ位置##fly", flyPosArr, 0.1f)) {
				scene_->GetDebugFlyCamera()->SetTranslate({ flyPosArr[0], flyPosArr[1], flyPosArr[2] });
			}
		} else {
			ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "[プレイヤー視点 アクティブ]");
			if (ImGui::Button("フリーカメラに切り替え")) {
				scene_->SetDebugCameraActive(true);
			}
			bool cinematicLockOnEnabled = scene_->IsCinematicLockOnCameraEnabled();
			if (ImGui::Checkbox("Cinematic lock-on camera", &cinematicLockOnEnabled)) {
				scene_->SetCinematicLockOnCameraEnabled(cinematicLockOnEnabled);
			}
			ImGui::Text("Cinematic: %s", (scene_->IsCinematicLockOnCameraEnabled() && scene_->HasLockedEnemy()) ? "ACTIVE" : "OFF");
		}
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 5) {
		DrawAnimationEditorUI();
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 6) {
		CG2::Engine::Input *input = CG2::Engine::Input::GetInstance();
		ImGui::Text("プレイヤー操作設定");
		ImGui::TextDisabled("変更を押した後、キーボードまたはマウスボタンを押して割り当てます。設定は resources/input_bindings.cfg に保存されます。");
		ImGui::TextColored(
			input->IsControllerConnected() ? ImVec4(0.25f, 1.0f, 0.45f, 1.0f) : ImVec4(1.0f, 0.70f, 0.25f, 1.0f),
			"コントローラー: %s (XInput Player 1)", input->IsControllerConnected() ? "接続済み" : "未接続");
		if (ImGui::Button("初期設定に戻す")) {
			input->ResetPlayerActionBindings();
			input->SavePlayerActionBindings();
		}
		ImGui::SameLine();
		ImGui::TextDisabled("キーボード・コントローラー・マウスは同時に使用できます。");
		ImGui::Separator();

		static int waitingForKeyboardAction = -1;
		static bool ignoreMouseCaptureUntilReleased = false;
		for (size_t actionIndex = 0; actionIndex < CG2::Engine::Input::GetPlayerActionCount(); ++actionIndex) {
			const CG2::Engine::PlayerAction action = static_cast<CG2::Engine::PlayerAction>(actionIndex);
			const CG2::Engine::PlayerActionBinding &binding = input->GetActionBinding(action);
			ImGui::PushID(static_cast<int>(actionIndex));
			ImGui::AlignTextToFramePadding();
			ImGui::Text("%s", CG2::Engine::Input::GetPlayerActionName(action));
			ImGui::SameLine(175.0f);
			if (waitingForKeyboardAction == static_cast<int>(actionIndex)) {
				ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.20f, 1.0f), "キーまたはマウスを押してください (Esc: キャンセル)");
				for (int keyNumber = 1; keyNumber < 256; ++keyNumber) {
					if (!input->TriggerKey(static_cast<BYTE>(keyNumber))) {
						continue;
					}
					if (keyNumber != DIK_ESCAPE) {
						input->SetKeyboardBinding(action, static_cast<BYTE>(keyNumber));
						input->SavePlayerActionBindings();
					}
					waitingForKeyboardAction = -1;
					break;
				}

				const bool mouseReleased = !input->PushMouseButton(0) && !input->PushMouseButton(1) &&
					!input->PushMouseButton(2) && !input->PushMouseButton(3);
				if (ignoreMouseCaptureUntilReleased && mouseReleased) {
					ignoreMouseCaptureUntilReleased = false;
				}
				if (waitingForKeyboardAction == static_cast<int>(actionIndex) && !ignoreMouseCaptureUntilReleased) {
					for (int button = 0; button < 4; ++button) {
						if (!input->TriggerMouseButton(button)) {
							continue;
						}
						input->SetMouseBinding(action, static_cast<CG2::Engine::MouseInput>(static_cast<int>(CG2::Engine::MouseInput::LeftButton) + button));
						input->SavePlayerActionBindings();
						waitingForKeyboardAction = -1;
						break;
					}
					if (waitingForKeyboardAction == static_cast<int>(actionIndex)) {
						if (input->GetMouseWheel() > 0) {
							input->SetMouseBinding(action, CG2::Engine::MouseInput::WheelUp);
							input->SavePlayerActionBindings();
							waitingForKeyboardAction = -1;
						} else if (input->GetMouseWheel() < 0) {
							input->SetMouseBinding(action, CG2::Engine::MouseInput::WheelDown);
							input->SavePlayerActionBindings();
							waitingForKeyboardAction = -1;
						}
					}
				}
			} else {
				const std::string keyLabel = CG2::Engine::Input::GetKeyboardKeyName(binding.keyboardKey);
				ImGui::Text("キー: %s", keyLabel.c_str());
				ImGui::SameLine();
				if (ImGui::Button("キー変更")) {
					waitingForKeyboardAction = static_cast<int>(actionIndex);
					// 「キー変更」を押した左クリックを、直後に割り当ててしまわないようにする。
					ignoreMouseCaptureUntilReleased = true;
				}
			}

			ImGui::SameLine(360.0f);
			ImGui::SetNextItemWidth(145.0f);
			const char *controllerLabel = CG2::Engine::Input::GetControllerInputName(binding.controllerInput);
			if (ImGui::BeginCombo("##controller", controllerLabel)) {
				for (size_t controllerIndex = 0; controllerIndex < CG2::Engine::Input::GetControllerInputCount(); ++controllerIndex) {
					const CG2::Engine::ControllerInput controllerInput = static_cast<CG2::Engine::ControllerInput>(controllerIndex);
					const bool selected = controllerInput == binding.controllerInput;
					if (ImGui::Selectable(CG2::Engine::Input::GetControllerInputName(controllerInput), selected)) {
						input->SetControllerBinding(action, controllerInput);
						input->SavePlayerActionBindings();
					}
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}

			ImGui::TextDisabled("マウス:");
			ImGui::SameLine(360.0f);
			ImGui::SetNextItemWidth(145.0f);
			const char *mouseLabel = CG2::Engine::Input::GetMouseInputName(binding.mouseInput);
			if (ImGui::BeginCombo("##mouse", mouseLabel)) {
				for (size_t mouseIndex = 0; mouseIndex < CG2::Engine::Input::GetMouseInputCount(); ++mouseIndex) {
					const CG2::Engine::MouseInput mouseInput = static_cast<CG2::Engine::MouseInput>(mouseIndex);
					const bool selected = mouseInput == binding.mouseInput;
					if (ImGui::Selectable(CG2::Engine::Input::GetMouseInputName(mouseInput), selected)) {
						input->SetMouseBinding(action, mouseInput);
						input->SavePlayerActionBindings();
					}
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();
		}
	} else if (scene_->GetEditorUI()->GetCurrentSimulationTarget() == 7) {
		static std::string packageMessage;
		static HANDLE packageProcess = nullptr;
		static bool includeDemoPlay = false;
		const bool projectFound = !FindProjectRoot().empty();
		const bool runningRelease = IsCurrentExecutableReleaseBuild();
		const std::filesystem::path zipPath = GetExecutablePackageZipPath();
		UpdateExecutablePackageStatus(packageProcess, zipPath, packageMessage);
		const bool packageCreationRunning = packageProcess != nullptr;
		ImGui::Text("実行ファイル生成");
		ImGui::TextWrapped("Release版のValkyrieStrike.exe、実行用DLL、resourcesをまとめ、配布用ZIPを作成します。");
		ImGui::Separator();
		ImGui::BeginDisabled(packageCreationRunning);
		ImGui::Checkbox("デモプレイを含める", &includeDemoPlay);
		ImGui::EndDisabled();
		ImGui::TextDisabled("ONにするとデモ専用EXEを同梱し、タイトルのTABでクリア演出デモを再生できます。");
		ImGui::Separator();
		if (!projectFound) {
			ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), "プロジェクトフォルダー内から起動した場合のみ使用できます。");
		} else if (packageCreationRunning) {
			ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f), "ZIP作成中です。完了までお待ちください。");
		} else {
			if (runningRelease) {
				ImGui::TextDisabled("現在Release版を実行中のため、実行ファイルを上書きするビルドはできません。");
				if (ImGui::Button("現在のRelease版をZIP作成")) {
					packageMessage = LaunchExecutablePackageCreation(true, includeDemoPlay, packageProcess)
						? "ZIP作成中です。完了を確認しています。"
						: "ZIP作成を開始できませんでした。";
				}
			} else if (ImGui::Button("ReleaseビルドしてZIP作成")) {
				packageMessage = LaunchExecutablePackageCreation(false, includeDemoPlay, packageProcess)
					? "ReleaseビルドとZIP作成中です。完了を確認しています。"
					: "実行ファイル生成を開始できませんでした。";
			}
			ImGui::TextDisabled("出力先: generated/packages/ValkyrieStrike_Playable-Release.zip");
		}
		if (!packageMessage.empty()) {
			ImGui::Spacing();
			ImGui::TextWrapped("%s", packageMessage.c_str());
		}
	}

	ImGui::EndChild();
	ImGui::End();
#endif
}

void SimulationManager::DrawSimulationSaveControls() {
#ifdef ENABLE_IMGUI
	ImGui::Separator();
	ImGui::InputText("保存名", simulationActionName_, IM_ARRAYSIZE(simulationActionName_));
	if (ImGui::Button("名前を付けて行動を保存")) {
		SaveNamedSimulationAction(kSimulationActionsFilePath, simulationActionName_);
	}
	ImGui::SameLine();
	if (ImGui::Button("保存一覧を更新")) {
		RefreshSimulationActionNames();
	}

	if (!simulationActionMessage_.empty()) {
		ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.45f, 1.0f), "%s", simulationActionMessage_.c_str());
	}
#endif
}
void SimulationManager::RefreshActionAnimationsList() {
	animationEditorPanel_.RefreshActionAnimationsList();
}

void SimulationManager::DrawAnimationEditorUI() {
	animationEditorPanel_.DrawUI(scene_ ? scene_->GetPlayer() : nullptr, scene_ && scene_->IsEditorPreviewPlaying());
}

void SimulationManager::AddBoneRotationFromDrag(const std::string& boneName, float deltaX, float deltaY) {
	animationEditorPanel_.AddBoneRotationFromDrag(boneName, deltaX, deltaY);
}

void SimulationManager::AddBoneTranslationFromDrag(const std::string& boneName, float deltaX, float deltaY) {
	animationEditorPanel_.AddBoneTranslationFromDrag(boneName, deltaX, deltaY);
}

void SimulationManager::UpdateShortcuts() {
	const bool isAnimationTabActive = scene_ && scene_->GetEditorUI() && scene_->GetEditorUI()->GetCurrentSimulationTarget() == 5;
	animationEditorPanel_.UpdateShortcuts(isAnimationTabActive, scene_ ? scene_->GetPlayer() : nullptr);
}

void SimulationManager::PushUndo() {
	animationEditorPanel_.PushUndo();
}

void SimulationManager::Undo() {
	animationEditorPanel_.Undo(scene_ ? scene_->GetPlayer() : nullptr);
}

void SimulationManager::Redo() {
	animationEditorPanel_.Redo(scene_ ? scene_->GetPlayer() : nullptr);
}

void SimulationManager::DeleteSelectedBonesKeyframes() {
	animationEditorPanel_.DeleteSelectedBonesKeyframes();
}

SimulationActionContext SimulationManager::MakeActionContext() {
	auto context = contexts_.action();
	context.setStatus = [this](const std::string& message) { simulationActionMessage_ = message; };
	context.refreshActionNames = [this](const std::string& name) {
		RefreshSimulationActionNames();
		const auto found = std::find(simulationActionNames_.begin(), simulationActionNames_.end(), name);
		if (found != simulationActionNames_.end()) selectedSimulationActionIndex_ = static_cast<int>(found - simulationActionNames_.begin());
	};
	return context;
}

void SimulationManager::DrawGameplayActionControls() {
#ifdef ENABLE_IMGUI
	ImGui::Separator();
	ImGui::Text("保存済みシミュレーション設定");
	ImGui::TextWrapped("シミュレーション画面で保存した内容を、現在のゲーム側の設定値として読み込みます。");
	if (ImGui::Button("保存一覧を更新")) {
		RefreshSimulationActionNames();
	}

	if (simulationActionNames_.empty()) {
		ImGui::TextDisabled("保存されたシミュレーション設定がありません。");
		if (!simulationActionMessage_.empty()) {
			ImGui::TextWrapped("%s", simulationActionMessage_.c_str());
		}
		return;
	}

	std::vector<const char *> actionNameItems;
	actionNameItems.reserve(simulationActionNames_.size());
	for (const std::string &name : simulationActionNames_) {
		actionNameItems.push_back(name.c_str());
	}

	if (selectedSimulationActionIndex_ >= static_cast<int>(actionNameItems.size())) {
		selectedSimulationActionIndex_ = 0;
	}

	ImGui::Combo("読み込む設定", &selectedSimulationActionIndex_, actionNameItems.data(), static_cast<int>(actionNameItems.size()));
	if (ImGui::Button("この設定をゲームに読み込む")) {
		ApplySimulationAction(kSimulationActionsFilePath, simulationActionNames_[selectedSimulationActionIndex_]);
	}

	if (!simulationActionMessage_.empty()) {
		ImGui::TextWrapped("%s", simulationActionMessage_.c_str());
	}
#endif
}
