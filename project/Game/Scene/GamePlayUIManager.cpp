#include "SimulationBossEditor.h"
#include "GamePlayUIManager.h"
#include "GamePlayScene.h"
#include "GamePlaySceneHelpers.h"
#include "Game/base/GameSettings.h"
#include "engine/Debug/ImGuiManager.h"
#include <externals/imgui/imgui.h>
#include "SimulationManager.h"
#include "MissilePresetManager.h"
#include "LockOnManager.h"
#include "engine/Utility/StageValidation.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/Input/Input.h"
#include "engine/Scene/SceneManager.h"
#include "engine/math/MyMath.h"
#include "Game/obstacle/Obstacle.h"
#include "3D/Object3dCommon.h"
#include "externals/json.hpp"
#include <Windows.h>
#include <cstdio>
#include <filesystem>
#include <shellapi.h>
#include <cmath>
#include <vector>

GamePlayUIManager::GamePlayUIManager(GamePlayScene* scene) : scene_(scene) {
}

void GamePlayUIManager::Initialize() {
}

void GamePlayUIManager::UpdateUI(const EditorPanels& initialPanels) {
    if (!scene_) return;
	effectTuningPanel_.UpdatePreviewTimer(ImGui::GetIO().DeltaTime);
#ifdef ENABLE_IMGUI
	if (CG2::Engine::ImGuiManager::IsVisible()) {
		EditorPanels panels = initialPanels;
		simulationControlPanel_.DrawEditorToolbar(panels.toolbar);

		ImGui::Begin("ゲーム設定");
		ImGui::Text("ゲーム設定");
		ImGui::TextWrapped("ゲーム内の設定をここで確認・変更できます。");
		ImGui::Separator();
		ImGui::Text("音声設定（変更は自動保存されます）");
		GameSettings& gameSettings = GameSettings::GetInstance();
		bool gameplayBgmEnabled = gameSettings.IsGameplayBgmEnabled();
		if (ImGui::Checkbox("ゲームプレイBGM", &gameplayBgmEnabled)) {
			gameSettings.SetGameplayBgmEnabled(gameplayBgmEnabled);
		}
		bool nonGameplayBgmEnabled = gameSettings.IsNonGameplayBgmEnabled();
		if (ImGui::Checkbox("ゲームプレイ外のBGM", &nonGameplayBgmEnabled)) {
			gameSettings.SetNonGameplayBgmEnabled(nonGameplayBgmEnabled);
		}
		bool soundEffectsEnabled = gameSettings.IsSoundEffectsEnabled();
		if (ImGui::Checkbox("効果音（SE）", &soundEffectsEnabled)) {
			gameSettings.SetSoundEffectsEnabled(soundEffectsEnabled);
		}
		panels.simulation->DrawGameplayActionControls();
		DrawAmmoSettingsUI(panels.ammo);
		ImGui::End();
		// 設定一覧と設定内容は、見本のように独立したドック枠として表示する。
		const char *engineSettingsCategories[] = {
			"表示・エフェクト",
			"カメラ",
			"敵・障害物",
			"敵撃破パーティクル",
			"レベルエディタ",
			"操作設定",
			"実行ファイル生成",
			"スラスター位置",
			"敵イベント・ボス戦",
			"境界シールド",
			"ゲームバランス",
			"チュートリアル",
		};

		simulationControlPanel_.DrawCategorySidebar(
			engineSettingsCategories, IM_ARRAYSIZE(engineSettingsCategories), currentEngineSettingsTarget_);

		ImGui::SetNextWindowSize(ImVec2(500.0f, 620.0f), ImGuiCond_Once);
		ImGui::Begin("設定内容");
		ImGui::Text("%s の設定", engineSettingsCategories[currentEngineSettingsTarget_]);
		ImGui::Separator();

		if (currentEngineSettingsTarget_ == 0) {
			scene_->DrawDisplaySettings(simulationControlPanel_, systemSettingsPanel_);
		}

		if (currentEngineSettingsTarget_ == 8) {
			panels.boss.selectedBossEditorPart = selectedBossEditorPart_;
			panels.boss.setSelectedBossEditorPart = [this](int part) { SetSelectedBossEditorPart(part); };
			panels.boss.setBossPosition = [this](const Vector3& position) { SetBossBattlePosition(position); };
			panels.boss.setBossTuning = [this](const Boss::Tuning& tuning) { SetBossTuning(tuning); };
			bossEditorPanel_.Draw(panels.boss);
		}

		if (currentEngineSettingsTarget_ == 1) {
			systemSettingsPanel_.DrawCameraDebugTab(panels.camera);
		}

		if (currentEngineSettingsTarget_ == 2) {
			if (panels.simulation) panels.simulation->DrawJammingControls();
			auto& placement = panels.placement;
			std::copy(std::begin(blenderEnemyName_), std::end(blenderEnemyName_), placement.draft.blenderEnemyName.begin());
			placement.draft.blenderEnemyTypeIndex = blenderEnemyTypeIndex_;
			std::copy(std::begin(blenderEnemyPosition_), std::end(blenderEnemyPosition_), placement.draft.blenderEnemyPosition.begin());
			std::copy(std::begin(blenderEnemyRotationDegrees_), std::end(blenderEnemyRotationDegrees_), placement.draft.blenderEnemyRotationDegrees.begin());
			placement.draft.enemyMousePlacementEnabled = enemyMousePlacementEnabled_;
			placement.draft.enemyMousePlacementHeight = enemyMousePlacementHeight_;
			placement.simulationSaveMessage = simulationSaveMessage_;
			placement.applyDraft = [this](const StagePlacementDraft& draft) {
				std::copy(draft.blenderEnemyName.begin(), draft.blenderEnemyName.end(), std::begin(blenderEnemyName_));
				blenderEnemyTypeIndex_ = draft.blenderEnemyTypeIndex;
				std::copy(draft.blenderEnemyPosition.begin(), draft.blenderEnemyPosition.end(), std::begin(blenderEnemyPosition_));
				std::copy(draft.blenderEnemyRotationDegrees.begin(), draft.blenderEnemyRotationDegrees.end(), std::begin(blenderEnemyRotationDegrees_));
				enemyMousePlacementEnabled_ = draft.enemyMousePlacementEnabled;
				enemyMousePlacementHeight_ = draft.enemyMousePlacementHeight;
			};
			stageEditorPanel_.DrawEnemyAndObstaclePanel(placement);
			const Obstacle::TerrainTilingStats terrainStats = Obstacle::GetTerrainTilingStats();
			ImGui::Separator();
			ImGui::Text("地面遠景パフォーマンス");
			ImGui::Text("描画呼び出し: %u（高詳細: %u）", terrainStats.drawCalls, terrainStats.highDetailDrawCalls);
			ImGui::Text("描画三角形: %llu", static_cast<unsigned long long>(terrainStats.drawnTriangles));
			ImGui::TextDisabled("旧3x3高詳細タイルなら: %llu 三角形", static_cast<unsigned long long>(terrainStats.legacyNineTileTriangles));
			ImGui::Text("地面処理時間: %.3f ms", terrainStats.updateMilliseconds);

			if (ImGui::TreeNode("外周平面・遠景フォグ・遠景山並み")) {
				Obstacle::FarTerrainSettings farSettings = Obstacle::GetFarTerrainSettings();
				bool farChanged = false;
				ImGui::Text("外周平面（Step 2）");
				farChanged |= ImGui::SliderFloat("外周平面の高さ調整", &farSettings.apronHeightOffset, -15.0f, 20.0f, "%.2f m");
				farChanged |= ImGui::SliderFloat("外周平面の広さ倍率", &farSettings.apronExtentMultiplier, 2.0f, 24.0f, "%.1f 倍");
				ImGui::TextDisabled("外周地面は単色＋フォグで描画（UVタイリングは不要）");
				farChanged |= ImGui::ColorEdit3("外周平面の色調", &farSettings.apronTint.x);
				farChanged |= ImGui::Checkbox("外周を霧の湖面にする", &farSettings.apronLakeEnabled);
				farChanged |= ImGui::SliderFloat("湖面の揺れ速度", &farSettings.apronWaveSpeed, 0.0f, 1.2f, "%.2f");
				ImGui::Separator();
				ImGui::Text("遠景ローポリ山並み（Step 4）");
				farChanged |= ImGui::Checkbox("遠景山並みを表示", &farSettings.enableDistantMountains);
				farChanged |= ImGui::SliderFloat("山並みリング半径", &farSettings.mountainRingRadius, 300.0f, 1800.0f, "%.0f m");
				farChanged |= ImGui::SliderFloat("山並みの高さ", &farSettings.mountainPeakHeight, 20.0f, 320.0f, "%.0f m");
				farChanged |= ImGui::ColorEdit3("山並みの色調", &farSettings.mountainTint.x);
				farChanged |= ImGui::Checkbox("外周・山・地形境界をワイヤー表示", &farSettings.debugWireframe);
				ImGui::TextDisabled("黄: 地形境界 / 青: 湖面外周 / 紫: 山リング");
				if (farChanged) {
					Obstacle::SetFarTerrainSettings(farSettings);
				}

				ImGui::Separator();
				ImGui::Text("遠景フォグ（湖面・山並みのみ）");
				ImGui::TextDisabled("通常の地形・プレイヤー・敵には適用されません。");
				CG2::Engine::Object3dCommon::FogSettings fogSettings = CG2::Engine::Object3dCommon::GetInstance()->GetFogSettings();
				bool fogChanged = false;
				fogChanged |= ImGui::Checkbox("距離フォグを有効化", &fogSettings.enabled);
				fogChanged |= ImGui::SliderFloat("フォグ開始距離", &fogSettings.start, 0.0f, 1500.0f, "%.0f m");
				fogChanged |= ImGui::SliderFloat("フォグ終了距離", &fogSettings.end, 50.0f, 3000.0f, "%.0f m");
				fogChanged |= ImGui::ColorEdit3("フォグ色（地平線）", &fogSettings.color.x);
				fogChanged |= ImGui::Checkbox("高さフォグを有効化", &fogSettings.heightEnabled);
				fogChanged |= ImGui::SliderFloat("霧が最も濃い高さ", &fogSettings.heightBottom, 0.0f, 250.0f, "%.0f m");
				fogChanged |= ImGui::SliderFloat("高さフォグの消える高さ", &fogSettings.heightTop, fogSettings.heightBottom + 1.0f, 500.0f, "%.0f m");
				fogChanged |= ImGui::SliderFloat("高さフォグの濃さ", &fogSettings.heightStrength, 0.0f, 1.0f, "%.2f");
				if (fogChanged) {
					CG2::Engine::Object3dCommon::GetInstance()->SetFogSettings(fogSettings);
				}
				ImGui::TreePop();
			}
		}

		if (currentEngineSettingsTarget_ == 3) {
			effectTuningPanel_.DrawDestructionEffectTab(panels.explosions, panels.camera.followCamera, scene_->GetPlayer());
		}

		{
			CG2::Engine::Camera* validationCamera = scene_->GetEditorCamera();
			stageEditorPanel_.DrawStageValidationOverlays(validationCamera);
		}

		if (currentEngineSettingsTarget_ == 4) {
			bool playing = panels.toolbar.readEditorPreviewPlaying();
			stageEditorPanel_.DrawBlenderAndPreviewPanel(playing, [&playing, reset = panels.toolbar.resetEditorPreview] {
				reset();
				playing = false;
			});
			panels.toolbar.setEditorPreviewPlaying(playing);
		}

		if (currentEngineSettingsTarget_ == 5) {
			systemSettingsPanel_.DrawPlayerInputBindingsTab();
		}

		if (currentEngineSettingsTarget_ == 6) {
			stageEditorPanel_.DrawPackageGeneratorPanel();
		}

		if (currentEngineSettingsTarget_ == 9) {
			effectTuningPanel_.DrawBoundaryShieldTab(
				*panels.boundarySettings,
				scene_->GetPlayer());
		}

		if (currentEngineSettingsTarget_ == 10) {
			playerTuningPanel_.DrawGameplayBalanceTab(panels.balance);
		}

		if (currentEngineSettingsTarget_ == 11) {
			systemSettingsPanel_.DrawTutorialRequirementsTab(*panels.tutorialRequirements);
		}

		if (currentEngineSettingsTarget_ == 7) {
			playerTuningPanel_.DrawThrusterTuningTab(scene_->GetPlayer());
		}
		if (currentEngineSettingsTarget_ != 7 && scene_->GetPlayer()) {
			scene_->GetPlayer()->SetBoosterPlacementMarkersVisible(false);
		}

		ImGui::End();
	}
#else
	(void)initialPanels;
#endif
}

void GamePlayUIManager::DrawAmmoSettingsUI(AmmoManager* ammo) {
	systemSettingsPanel_.DrawAmmoSettingsSection(ammo);
}

void GamePlayUIManager::BindBossSettings(SimulationBossEditorContext& context) {
	context.readSettings = [this] {
		BossEditorSettings settings;
		std::copy(std::begin(bossBattlePosition_), std::end(bossBattlePosition_), settings.position.begin());
		settings.tuning = bossTuning_;
		return settings;
	};
	context.settings = context.readSettings();
	context.applySettings = [this](const BossEditorSettings& settings) {
		SetBossBattlePosition({ settings.position[0], settings.position[1], settings.position[2] });
		SetBossTuning(settings.tuning);
	};
	context.statusMessage = bossTuningMessage_;
	context.setStatus = [this](const std::string& message) { SetBossTuningMessage(message); };
}

bool GamePlayUIManager::SaveBossSettings(const std::string& path, const SimulationBossEditorContext& context) {
	SimulationBossEditorContext boundContext = context;
	BindBossSettings(boundContext);
	return SimulationBossEditor::SaveSettings(path, boundContext);
}

bool GamePlayUIManager::LoadBossSettings(const std::string& path, bool verbose, const SimulationBossEditorContext& context) {
	SimulationBossEditorContext boundContext = context;
	BindBossSettings(boundContext);
	return SimulationBossEditor::LoadSettings(path, verbose, boundContext);
}

void GamePlayUIManager::DrawBossControls(const SimulationBossEditorContext& context) {
	SimulationBossEditorContext boundContext = context;
	BindBossSettings(boundContext);
	SimulationBossEditor::DrawControls(boundContext);
}
