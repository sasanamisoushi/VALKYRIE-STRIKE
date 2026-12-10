#pragma once

#include <string>
#include <vector>
#include "BossEditorPanel.h"
#include "EffectTuningPanel.h"
#include "PlayerTuningPanel.h"
#include "SimulationControlPanel.h"
#include "StageEditorPanel.h"
#include "SystemSettingsPanel.h"
#include "Game/enemy/Boss.h"

class GamePlayScene;
namespace CG2::Engine { class ExplosionManager; }
struct SimulationBossEditorContext;

// ゲームプレイUIおよびシミュレーションツールのUI描画を管理するクラス
class GamePlayUIManager {
public:
	struct EditorPanels {
		EditorToolbarContext toolbar;
		BossEditorPanelContext boss;
		StagePlacementPanelContext placement;
		CameraDebugPanelContext camera;
		PlayerBalancePanelContext balance;
		SimulationManager* simulation = nullptr;
		CG2::Engine::ExplosionManager* explosions = nullptr;
		AmmoManager* ammo = nullptr;
		BoundaryShieldSettingsManager* boundarySettings = nullptr;
		TutorialRequirementsManager* tutorialRequirements = nullptr;
	};

	GamePlayUIManager(GamePlayScene* scene);
	~GamePlayUIManager() = default;

	void Initialize();
	void UpdateUI(const EditorPanels& panels);
	// 編集停止中でも撃破エフェクトの更新を許可するためのフラグ。
	bool IsDestructionEffectPreviewActive() const { return effectTuningPanel_.IsDestructionEffectPreviewActive(); }

	bool SaveBossSettings(const std::string& path, const SimulationBossEditorContext& context);
	bool LoadBossSettings(const std::string& path, bool verbose, const SimulationBossEditorContext& context);
	void DrawBossControls(const SimulationBossEditorContext& context);
	const std::string& GetBossTuningMessage() const { return bossTuningMessage_; }
	void DrawAmmoSettingsUI(AmmoManager* ammo);

	bool IsEnemyMousePlacementEnabled() const { return enemyMousePlacementEnabled_; }
	float GetEnemyMousePlacementHeight() const { return enemyMousePlacementHeight_; }
	int GetBlenderEnemyTypeIndex() const { return blenderEnemyTypeIndex_; }
	const char* GetBlenderEnemyName() const { return blenderEnemyName_; }
	const float* GetBlenderEnemyRotationDegrees() const { return blenderEnemyRotationDegrees_; }
	void SetSimulationSaveMessage(const std::string& message) { simulationSaveMessage_ = message; }
	void SetBossTuningMessage(const std::string& message) { bossTuningMessage_ = message; }
	bool IsBossEditorTargetSelected() const { return currentEngineSettingsTarget_ == 8; }
	int GetSelectedBossEditorPart() const { return selectedBossEditorPart_; }
	void SetSelectedBossEditorPart(int partIndex) { selectedBossEditorPart_ = partIndex; }
	bool IsBossEditorSelectionDragging() const { return bossEditorSelectionDrag_; }
	void SetBossEditorSelectionDragging(bool dragging) { bossEditorSelectionDrag_ = dragging; }
	void SetBossBattlePosition(const Vector3& pos) {
		bossBattlePosition_[0] = pos.x;
		bossBattlePosition_[1] = pos.y;
		bossBattlePosition_[2] = pos.z;
	}
	void SetBossTuning(const Boss::Tuning& tuning) { bossTuning_ = tuning; }
	Vector3 GetBossBattlePosition() const { return { bossBattlePosition_[0], bossBattlePosition_[1], bossBattlePosition_[2] }; }
	const Boss::Tuning& GetBossTuning() const { return bossTuning_; }
	int GetCurrentSimulationTarget() const { return currentSimulationTarget_; }
	void SetCurrentSimulationTarget(int target) { currentSimulationTarget_ = (target >= 0 && target <= 7) ? target : 0; }

private:
	void BindBossSettings(SimulationBossEditorContext& context);

	GamePlayScene* scene_ = nullptr;

	int currentSimulationTarget_ = 0;
	int currentEngineSettingsTarget_ = 0;
	std::string simulationSaveMessage_;
	char blenderEnemyName_[64] = "Enemy";
	int blenderEnemyTypeIndex_ = 0;
	float blenderEnemyPosition_[3] = { 0.0f, 3.0f, 50.0f };
	float blenderEnemyRotationDegrees_[3] = { 0.0f, 0.0f, 0.0f };
	bool enemyMousePlacementEnabled_ = false;
	float enemyMousePlacementHeight_ = 3.0f;

	PlayerTuningPanel playerTuningPanel_;
	SimulationControlPanel simulationControlPanel_;
	StageEditorPanel stageEditorPanel_;
	EffectTuningPanel effectTuningPanel_;
	SystemSettingsPanel systemSettingsPanel_;
	// 「敵 & イベント」内のボス戦テスト・調整に使う保持値。
	float bossBattlePosition_[3] = { 0.0f, 8.0f, 30.0f };
	Boss::Tuning bossTuning_{};
	std::string bossTuningMessage_;
	BossEditorPanel bossEditorPanel_;
	// -1: 未選択、0: ボス本体、1以降: 後部スラスター。
	int selectedBossEditorPart_ = -1;
	bool bossEditorSelectionDrag_ = false;
};
