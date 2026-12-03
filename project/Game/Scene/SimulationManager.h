#pragma once

#include <string>
#include <vector>
#include "AnimationEditorPanel.h"
#include "engine/Camera/Camera.h"
#include "Game/enemy/Enemy.h"
#include "Game/Player/Player.h"
#include "Game/bullet/Missile.h"
#include "externals/json.hpp"

#include <set>
#include <functional>

class GamePlayScene;
struct SimulationActionContext;
struct SimulationBossEditorContext;
struct SimulationSceneJsonContext;

class SimulationManager {
public:
	struct ContextFactories {
		std::function<SimulationSceneJsonContext()> sceneJson;
		std::function<SimulationActionContext()> action;
		std::function<SimulationBossEditorContext()> boss;
	};
	SimulationManager(GamePlayScene* scene, ContextFactories factories);
	void DrawGameplayActionControls();
	bool SaveCurrentSimulationLayoutToSceneJson(const std::string &filePath);
	// ゲーム内レベルエディタで作成した敵を、Blender と共通の scene.json 形式で保存する。
	bool AddEnemySpawnToSceneJson(
		const std::string &filePath,
		const std::string &name,
		const std::string &enemyType,
		const Vector3 &position,
		const Vector3 &rotation);
	// scene.json 内の敵オブジェクトの並びを入れ替え、初期スポーン順を変更する。
	bool MoveEnemySpawnInSceneJson(const std::string &filePath, size_t sourceIndex, size_t targetIndex);
	void RefreshSimulationActionNames();
	bool SaveNamedSimulationAction(const std::string &filePath, const std::string &actionName);
	bool ApplySimulationAction(const std::string &filePath, const std::string &actionName);
	void DrawSimulationScreenUI();
	void DrawSimulationSaveControls();
	// ゲーム画面の編集サイドバーとシミュレーション画面で共用するボス調整欄。
	void DrawBossBattleControls();
	// ステージ保存データを変更せず、実行時の敵だけを判定比較用ボスへ置き換える。
	void StartDebugTestArena() const;
	void StartJammingTestArena() const;
	void StartSpecialAttackTest() const;
	void DrawJammingControls() const;
	// ボスの位置・スラスター位置を含む調整値を、次回のボス戦にも使えるJSONへ保存する。
	bool SaveBossThrusterSettings(const std::string& filePath = "resources/boss_thruster_settings.json");
	bool LoadBossThrusterSettings(const std::string& filePath = "resources/boss_thruster_settings.json", bool verbose = true);

	void DrawAnimationEditorUI();
	void RefreshActionAnimationsList();

	const std::set<std::string>& GetSelectedBoneNames() const { return animationEditorPanel_.GetSelectedBoneNames(); }
	void AddSelectedBoneName(const std::string& name) { animationEditorPanel_.AddSelectedBoneName(name); }
	void RemoveSelectedBoneName(const std::string& name) { animationEditorPanel_.RemoveSelectedBoneName(name); }
	void ClearSelectedBones() { animationEditorPanel_.ClearSelectedBones(); }
	bool IsBoneSelected(const std::string& name) const { return animationEditorPanel_.IsBoneSelected(name); }
	
	void AddBoneRotationFromDrag(const std::string& boneName, float deltaX, float deltaY);
	void AddBoneTranslationFromDrag(const std::string& boneName, float deltaX, float deltaY);
	
	void UpdateShortcuts();
	void PushUndo();
	void Undo();
	void Redo();
	void DeleteSelectedBonesKeyframes();

private:
	char simulationActionName_[64] = "Action1";
	std::vector<std::string> simulationActionNames_;
	int selectedSimulationActionIndex_ = 0;
	std::string simulationActionMessage_;
	mutable int simulationPlaybackMode_ = 0;
	float newEnemyPos[3] = { 0.0f, 0.0f, 50.0f };
	SimulationActionContext MakeActionContext();
	ContextFactories contexts_;

	GamePlayScene* scene_;
	mutable std::string jammingTestMessage_;
	AnimationEditorPanel animationEditorPanel_;
};

