#include "GamePlayScene.h"
#include "GamePlaySceneHelpers.h"
#include "EnemyFactory.h"
#include "BossSpawnController.h"
#include "SimulationSceneJsonEditor.h"
#include "SimulationBossEditor.h"
#include "SimulationActionLibrary.h"
#include "MissilePresetManager.h"
#include "LockOnManager.h"
#include "Game/base/GameSettings.h"
#include <externals/imgui/imgui.h>
#include <cmath>

namespace {
void FocusDebugCamera(CG2::Engine::FlyCamera* camera, const Vector3& target, float distance) {
	if (!camera) return;
	const Vector3 position = { target.x, target.y + distance * 0.24f, target.z - distance };
	camera->SetTranslate(position);
	camera->SetQuaternion(MakeLookQuaternion(SubtractVector3(target, position)));
	camera->CG2::Engine::Camera::Update();
}
}

SimulationSceneJsonContext GamePlayScene::MakeSceneJsonContext() {
	SimulationSceneJsonContext context;
	context.player = player_.get();
	context.enemies = GetEditorEnemies();
	for (const auto& obstacle : obstacles_) context.obstacles.push_back(obstacle.get());
	context.enemySpawns = enemySpawns_;
	context.syncWriteTime = [this](const std::string& path) { stageReloadController_.SyncWriteTime(path); };
	context.applySavedLayout = [this](const std::vector<EnemySpawnData>& spawns,
		const std::vector<std::pair<const Enemy*, size_t>>& assignments) {
		enemySpawns_ = spawns;
		for (const auto& [identity, index] : assignments) {
			for (const auto& enemy : enemies_) {
				if (enemy.get() == identity) {
					enemy->SetSpawnPointIndex(index);
					break;
				}
			}
		}
	};
	context.setStatus = [this](const std::string& message) { uiManager_->SetSimulationSaveMessage(message); };
	context.reloadSceneJson = [this] { ReloadSceneJson(); };
	return context;
}

SimulationActionContext GamePlayScene::MakeActionContext() {
	SimulationActionContext context;
	context.player = player_.get();
	context.enemies = GetEditorEnemies();
	for (const auto& obstacle : obstacles_) context.obstacles.push_back(obstacle.get());
	context.enemySpawns = enemySpawns_;
	context.explosionManager = explosionManager_.get();
	context.missileParams = CollectSimulationMissileSettings();
	context.applyAction = [this](const json& action) { return ApplySimulationActionData(action); };
	return context;
}

SimulationBossEditorContext GamePlayScene::MakeBossEditorContext() {
	SimulationBossEditorContext context;
	context.findActiveBoss = [this] { return FindEditorBoss(); };
	context.startBossBattle = [this] { StartEditorBossBattle(); };
	context.readDisplay = [this] {
		return BossTestDisplaySettings{ showDebugColliders, showSideShieldCollisionComparison_, debugTestEnableShieldCollisionProjectileTest_, debugTestShowStage_, debugTestShowPlayer_, debugTestShowBoss_, debugTestShowProjectiles_, debugTestShowParticles_, debugTestShowHud_ };
	};
	context.display = context.readDisplay();
	context.applyDisplay = [this](const BossTestDisplaySettings& settings) {
		showDebugColliders = settings.showDebugColliders;
		showSideShieldCollisionComparison_ = settings.showSideShieldCollisionComparison;
		debugTestEnableShieldCollisionProjectileTest_ = settings.enableShieldCollisionProjectileTest;
		debugTestShowStage_ = settings.showTestStage;
		debugTestShowPlayer_ = settings.showTestPlayer;
		debugTestShowBoss_ = settings.showTestBoss;
		debugTestShowProjectiles_ = settings.showTestProjectiles;
		debugTestShowParticles_ = settings.showTestParticles;
		debugTestShowHud_ = settings.showTestHud;
	};
	context.startDebugTestArena = [this] { StartShieldTestArena(); };
	context.focusDebugCameraOnShield = [this](int face) {
			Boss* boss = nullptr;
			for (const auto& enemy : enemies_) {
				if (auto* candidate = dynamic_cast<Boss*>(enemy.get()); candidate && !candidate->IsDead()) { boss = candidate; break; }
			}
			if (!boss) return;
			SetDebugCameraActive(true);
			const Vector3 target = face >= 0 ?
				boss->GetLockOnPartPosition(boss->GetTurretCount() + static_cast<size_t>(face)) : boss->GetBodyLockOnPosition();
			FocusDebugCamera(debugFlyCamera_.get(), target, face >= 0 ? 12.0f : 22.0f);
		};
	context.selectSimulationCategory = [this](int category) { uiManager_->SetCurrentSimulationTarget(category); };
	return context;
}

void GamePlayScene::StartShieldTestArena() {
	if (!uiManager_) return;
	mode_ = GamePlayScene::Mode::DebugTestArena;
	ClearAllEnemyReferences();
	enemies_.clear();
	// 通常ステージの保存データには触れず、実行中の敵だけを検証用ボスに置き換える。
	uiManager_->SetBossBattlePosition({ 0.0f, 4.0f, 30.0f });
	BossSpawnController spawner;
	spawner.Spawn({ 0.0f, 4.0f, 30.0f }, &uiManager_->GetBossTuning(), obstacles_, enemies_);
	bossEncounterState_.MarkBossSpawned();
	gameOverSequence_.Reset();
	// テストアリーナは停止状態から開始する。必要なものだけ表示し、再生は利用者が明示的に開始する。
	isEditorPreviewPlaying_ = false;
	debugTestShowStage_ = true;
	debugTestShowPlayer_ = true;
	debugTestShowBoss_ = true;
	debugTestShowProjectiles_ = true;
	debugTestShowParticles_ = true;
	debugTestShowHud_ = true;
	showDebugColliders = true;
	showSideShieldCollisionComparison_ = true;
	debugTestEnableShieldCollisionProjectileTest_ = true;
	SetDebugCameraActive(true);
	FocusDebugCamera(debugFlyCamera_.get(), { 0.0f, 5.0f, 30.0f }, 22.0f);
	for (const auto& enemy : enemies_) {
		if (auto* boss = dynamic_cast<Boss*>(enemy.get())) {
			boss->SetSideShieldManualPreview(true);
			boss->SetSideShieldPreviewDeployProgress(1.0f);
			break;
		}
	}
	uiManager_->SetBossTuningMessage("テストアリーナを停止状態で開始しました。ボスは攻撃せず、プレイヤー弾だけで旧・新シールド判定を比較できます。");
}

void GamePlayScene::StartJammingArena() {
	if (!player_) return;
	Vector3 base = player_->GetPosition();
	base.y = (std::max)(base.y, 12.0f);
	mode_ = GamePlayScene::Mode::DebugTestArena;
	ClearAllEnemyReferences();
	enemies_.clear();
	enemySpawnManager_.Clear();
	CG2::Engine::ParticleManager* particles = environmentRenderer_ ? environmentRenderer_->GetParticleManager() : nullptr;
	if (missileManager_) missileManager_->Initialize(particles);
	if (enemyBulletManager_) enemyBulletManager_->Initialize();
	if (explosionManager_) explosionManager_->ClearEffects();
	gameOverSequence_.Reset();
	bossClearSequence_.Reset();
	bossEncounterState_.MarkBossSpawned();
	pauseMenuState_.Reset();
	// 途中のワープ・登場加速・特殊攻撃をテストへ持ち越さない。
	warpExitPresentation_.Reset();
	introBoostState_.Reset();
	specialAttackState_.Reset();
	songState_.Reset();
	playerWeaponController_.Reset();
	songFlightTrailRenderer_.Reset();
	player_->SetSongActive(false);
	const std::string modelName = player_->GetModelName();
	player_->Initialize(modelName);
	ApplyGameplayBalanceSettings();
	player_->SetPosition(base);
	player_->ChangeMode(PlayerMode::Gerwalk, true);
	player_->SetRotation({0, 0, 0});
	player_->SetVelocity({0, 0, 0});
	auto jammer = std::make_unique<JammerEnemy>();
	jammer->Initialize({base.x, base.y, base.z + 40.0f});
	jammer->SetStationaryTestMode(true);
	jammer->BeginJammingTest();
	enemies_.push_back(std::move(jammer));
	debugTestEnableShieldCollisionProjectileTest_ = false;
	showSideShieldCollisionComparison_ = false;
	showDebugColliders = false;
	debugTestShowStage_ = true;
	debugTestShowPlayer_ = true;
	debugTestShowBoss_ = true;
	debugTestShowProjectiles_ = true;
	debugTestShowParticles_ = true;
	debugTestShowHud_ = true;
	isEditorPreviewPlaying_ = true;
	SetDebugCameraActive(false);
}

void GamePlayScene::ActivateSpecialAttackTest() {
	if (!player_) return;
	const GameplayBalanceSettings& balance = gameplayBalanceSettings_.Get();
	specialAttackState_.Reset();
	if (specialAttackState_.TryStart(balance.specialAttackCost, balance.specialAttackCutInFrames)) {
		player_->SetSpecialAttackActive(true);
	}
}

void GamePlayScene::StartEditorBossBattle() {
	if (!uiManager_) return;
	ClearAllEnemyReferences();
	enemies_.clear();
	BossSpawnController{}.Spawn(uiManager_->GetBossBattlePosition(), &uiManager_->GetBossTuning(), obstacles_, enemies_);
	bossEncounterState_.MarkBossSpawned();
	gameOverSequence_.Reset();
	SetEditorPreviewPlaying(true);
}

void GamePlayScene::SpawnEditorEnemy(const Vector3& position) {
	EnemySpawnData data{};
	data.position = position;
	EnemyFactory factory;
	if (auto enemy = factory.Create(data, Enemy::kNoSpawnPoint, obstacles_)) {
		enemies_.push_back(std::move(enemy));
	}
}

void GamePlayScene::AddEditorReinforcement(size_t trigger, size_t target, int delay) {
	if (trigger >= enemySpawns_.size() || target >= enemySpawns_.size()) return;
	enemyEventManager_.AddEvent(enemySpawns_[trigger].name, enemySpawns_[target].name, delay);
	enemySpawns_[target].isInitialSpawn = false;
}

void GamePlayScene::DrawMissileSettings() {
	missilePresetManager_->DrawMissileSettingsUI();
}

#ifdef ENABLE_IMGUI

void GamePlayScene::DrawDisplaySettings(const SimulationControlPanel& panel, const SystemSettingsPanel& settings) {
	ImGui::TextUnformatted("敵の方向表示");
	float ringRadius = GameSettings::GetInstance().GetEnemyDirectionRingRadius();
	if (ImGui::SliderFloat("中央の円の半径 (px)", &ringRadius, 40.0f, 400.0f, "%.0f")) {
		GameSettings::GetInstance().SetEnemyDirectionRingRadius(ringRadius);
	}
	ImGui::TextDisabled("変更は即時反映され、次回起動時も維持されます。");
	ImGui::Separator();
	DebugDisplayControlsContext controls{};
	controls.showPlane = showPlane;
	controls.showSphere = showSphere;
	controls.showTrail = showTrail;
	controls.showModel = showModel;
	controls.showBones = showBones;
	controls.showSprite = showSprite;
	controls.showDebugColliders = showDebugColliders;
	controls.isDebugCameraActive = isDebugCameraActive_;
	controls.setDebugCameraActive = [this](bool active) { SetDebugCameraActive(active); };
	controls.apply = [this](const DebugDisplayControlsContext& settings) {
		showPlane = settings.showPlane;
		showSphere = settings.showSphere;
		showTrail = settings.showTrail;
		showModel = settings.showModel;
		showBones = settings.showBones;
		showSprite = settings.showSprite;
		showDebugColliders = settings.showDebugColliders;
	};
	environmentRenderer_->DrawVisibilityControls(panel, controls);
	ImGui::Separator();
	ImGui::Text("GPUパーティクルの操作");
	bool gpuChanged = false;
	if (environmentRenderer_->GetParticleManager()->HasGpuEmitter()) {
		auto settings = environmentRenderer_->GetParticleManager()->GetEmitterSettings();
		if (ImGui::DragFloat3("位置", &settings.position.x, 0.01f)) gpuChanged = true;
		if (ImGui::DragFloat("射出半径", &settings.radius, 0.01f, 0.0f)) gpuChanged = true;
		if (ImGui::DragInt("射出数", &settings.count, 1, 0, 1000)) gpuChanged = true;
		if (ImGui::DragFloat("射出間隔", &settings.frequency, 0.01f, 0.01f, 10.0f)) gpuChanged = true;
		if (gpuChanged) environmentRenderer_->GetParticleManager()->SetEmitterSettings(settings);
	}

	if (ImGui::Button("GPUパーティクルを再初期化") || gpuChanged) {
		environmentRenderer_->GetParticleManager()->RequestGpuInitialize();
	}

	ImGui::Separator();
	ImGui::Text("アニメーション制御");
	const char *animationNames[] = { "AnimatedCube", "simpleSkin", "sneakWalk", "walk" };
	if (ImGui::Combo("アニメーション", &currentAnimationIndex, animationNames, IM_ARRAYSIZE(animationNames))) {
		std::string dir, file, loadFile;
		if (currentAnimationIndex == 0) { dir = "resources/AnimatedCube"; file = "AnimatedCube.gltf"; loadFile = "AnimatedCube/AnimatedCube.gltf"; } else if (currentAnimationIndex == 1) { dir = "resources/simpleSkin"; file = "simpleSkin.gltf"; loadFile = "simpleSkin/simpleSkin.gltf"; } else if (currentAnimationIndex == 2) { dir = "resources/human"; file = "sneakWalk.gltf"; loadFile = "human/sneakWalk.gltf"; } else if (currentAnimationIndex == 3) { dir = "resources/human"; file = "walk.gltf"; loadFile = "human/walk.gltf"; }

		animationData = CG2::Engine::LoadAnimationFile(dir, file);
		CG2::Engine::Node rootNode = CG2::Engine::Model::LoadNodeHierarchy(dir, file);
		skeleton = CG2::Engine::CreateSkeleton(rootNode);
		if (!skeleton.joints.empty()) {
			skeleton.joints[skeleton.root].transform.translate = { 0.0f, 0.0f, 0.0f };
		}
		animationTime = 0.0f;

		CG2::Engine::ModelManager::GetInstance()->LoadModel(loadFile);
		myModelObject->SetModel(loadFile);
		if (myModelObject->GetModel()) {
			myModelObject->CreateSkinCluster(skeleton);
		}
		showModel = true;
		enableSkinning = true;

		// モデルに応じた適切なスケールを自動設定する
		if (currentAnimationIndex == 0) {
			modelScale = 1.0f;
		} else {
			modelScale = 1.0f;  // simpleSkinなどは等倍で人間サイズ
		}
	}
	ImGui::Checkbox("スキニング (ガワを動かす)", &enableSkinning);
	ImGui::SliderFloat("モデルスケール", &modelScale, 0.001f, 1.0f);
	if (ImGui::Checkbox("アニメーション再生", &playAnimation)) {}
	ImGui::SliderFloat("再生時間", &animationTime, 0.0f, animationData.duration);
	environmentRenderer_->DrawGeometrySettings();
	missilePresetManager_->DrawMissileSettingsUI();
	//スプライトの座標を配列に格納
	Vector2 currentPos = sprite->GetPosition();
	float pos[2] = { currentPos.x,currentPos.y };

	//スライダーでスプライトの座標を変更できるようにする
	ImGui::SliderFloat2("Sprite Position", pos, 0.0f, 1280.0f, "%.1f");

	//スライダーで変更された座標をスプライトに反映
	sprite->SetPosition({ pos[0],pos[1] });

	settings.DrawEnemyEventToolSection(enemyEventManager_, enemySpawns_);
}
#endif

SimulationActionMissileParams GamePlayScene::CollectSimulationMissileSettings() const {
	return {
		missileNormalSpeed,
		missileNormalScale,
		missileNormalCollisionRadius,
		missileNormalLifeTime,
		missileSpeed,
		missileAmpX,
		missileAmpZ,
		missileAmpY,
		missileFreqY,
		missileBaseY,
		missileHomingStrength,
		missileHomingScale,
		missileHomingCollisionRadius,
		missileTrailWidth,
		missileLifeTime,
		missileMuzzleOffset
	};
}

void GamePlayScene::ApplySimulationMissileSettings(const SimulationActionMissileParams& params) {
	auto finite = [](float value, float fallback) { return std::isfinite(value) ? value : fallback; };
	missileNormalSpeed = (std::max)(finite(params.normalSpeed, missileNormalSpeed), 0.001f);
	missileNormalScale = (std::max)(finite(params.normalScale, missileNormalScale), 0.001f);
	missileNormalCollisionRadius = (std::max)(finite(params.normalCollisionRadius, missileNormalCollisionRadius), 0.001f);
	missileNormalLifeTime = (std::max)(params.normalLifeTime, 1);
	missileSpeed = (std::max)(finite(params.speed, missileSpeed), 0.001f);
	missileAmpX = finite(params.ampX, missileAmpX);
	missileAmpZ = finite(params.ampZ, missileAmpZ);
	missileAmpY = finite(params.ampY, missileAmpY);
	missileFreqY = (std::max)(finite(params.freqY, missileFreqY), 0.0f);
	missileBaseY = finite(params.baseY, missileBaseY);
	missileHomingStrength = std::clamp(finite(params.homingStrength, missileHomingStrength), 0.0f, 1.0f);
	missileHomingScale = (std::max)(finite(params.homingScale, missileHomingScale), 0.001f);
	missileHomingCollisionRadius = (std::max)(finite(params.homingCollisionRadius, missileHomingCollisionRadius), 0.001f);
	missileTrailWidth = (std::max)(finite(params.trailWidth, missileTrailWidth), 0.001f);
	missileLifeTime = (std::max)(params.lifeTime, 1);
	missileMuzzleOffset = (std::max)(finite(params.muzzleOffset, missileMuzzleOffset), 0.0f);
}

bool GamePlayScene::ApplySimulationActionData(const json& data) {
	const json* action = &data;
	ClearAllEnemyReferences();
	if (lockOnManager_) lockOnManager_->CancelMultiLock();
	ResetCinematicLockOnCamera();
	gameOverSequence_.Reset();

	if (player_ && action->contains("player") && (*action)["player"].is_object()) {
		const json& playerData = (*action)["player"];
		if (playerData.contains("modeParams") && playerData["modeParams"].is_array()) {
			const json& modeParams = playerData["modeParams"];
			for (int modeIndex = 0; modeIndex < 3 && modeIndex < static_cast<int>(modeParams.size()); ++modeIndex) {
				PlayerModeParams params = player_->GetModeParams(static_cast<PlayerMode>(modeIndex));
				ApplyPlayerModeParamsFromJson(modeParams[modeIndex], params);
				player_->SetModeParams(static_cast<PlayerMode>(modeIndex), params);
			}
		}

		const int modeIndex = std::clamp(ReadJsonInt(playerData, "mode", 0), 0, 2);
		player_->ChangeMode(static_cast<PlayerMode>(modeIndex));
		player_->SetPosition(ReadVector3Json(playerData.value("position", json::array()), player_->GetPosition()));
		player_->SetRotation(ReadVector3Json(playerData.value("rotation", json::array()), { 0.0f, 0.0f, 0.0f }));
	}

	if (action->contains("missile") && (*action)["missile"].is_object()) {
		const json& missileData = (*action)["missile"];
		auto mp = CollectSimulationMissileSettings();
		mp.normalSpeed = ReadJsonFloat(missileData, "normalSpeed", mp.normalSpeed);
		mp.normalScale = ReadJsonFloat(missileData, "normalScale", mp.normalScale);
		mp.normalCollisionRadius = ReadJsonFloat(missileData, "normalCollisionRadius", mp.normalCollisionRadius);
		mp.normalLifeTime = ReadJsonInt(missileData, "normalLifeTime", mp.normalLifeTime);
		mp.speed = ReadJsonFloat(missileData, "speed", mp.speed);
		mp.ampX = ReadJsonFloat(missileData, "ampX", mp.ampX);
		mp.ampZ = ReadJsonFloat(missileData, "ampZ", mp.ampZ);
		mp.ampY = ReadJsonFloat(missileData, "ampY", mp.ampY);
		mp.freqY = ReadJsonFloat(missileData, "freqY", mp.freqY);
		mp.baseY = ReadJsonFloat(missileData, "baseY", mp.baseY);
		mp.homingStrength = ReadJsonFloat(missileData, "homingStrength", mp.homingStrength);
		mp.homingScale = ReadJsonFloat(missileData, "homingScale", mp.homingScale);
		mp.homingCollisionRadius = ReadJsonFloat(missileData, "homingCollisionRadius", mp.homingCollisionRadius);
		mp.trailWidth = ReadJsonFloat(missileData, "trailWidth", mp.trailWidth);
		mp.lifeTime = ReadJsonInt(missileData, "lifeTime", mp.lifeTime);
		mp.muzzleOffset = ReadJsonFloat(missileData, "muzzleOffset", mp.muzzleOffset);
		ApplySimulationMissileSettings(mp);
	}

	if (explosionManager_ && action->contains("explosion") && (*action)["explosion"].is_object()) {
		const json& explosionData = (*action)["explosion"];
		auto config = explosionManager_->GetConfig();
		config.count = ReadJsonInt(explosionData, "count", config.count);
		if (explosionData.contains("color") && explosionData["color"].is_array() && explosionData["color"].size() >= 4) {
			for (int index = 0; index < 4; ++index) {
				config.color[index] = explosionData["color"][index].get<float>();
			}
		}
		config.speed = ReadJsonFloat(explosionData, "speed", config.speed);
		config.speedVariance = ReadJsonFloat(explosionData, "speedVariance", config.speedVariance);
		config.scale = ReadJsonFloat(explosionData, "scale", config.scale);
		config.scaleVariance = ReadJsonFloat(explosionData, "scaleVariance", config.scaleVariance);
		config.lifeTimeMin = ReadJsonFloat(explosionData, "lifeTimeMin", config.lifeTimeMin);
		config.lifeTimeMax = ReadJsonFloat(explosionData, "lifeTimeMax", config.lifeTimeMax);
		config.posVariance = ReadJsonFloat(explosionData, "posVariance", config.posVariance);
		config.destructionParticleType = (std::clamp)(ReadJsonInt(explosionData, "destructionParticleType", config.destructionParticleType), 0, 3);
		if (explosionData.contains("smokeColor") && explosionData["smokeColor"].is_array() && explosionData["smokeColor"].size() >= 4) {
			for (int index = 0; index < 4; ++index) {
				config.smokeColor[index] = explosionData["smokeColor"][index].get<float>();
			}
		}
		config.flameToSmokeScale = ReadJsonFloat(explosionData, "flameToSmokeScale", config.flameToSmokeScale);
		config.flameToSmokeTransition = ReadJsonFloat(explosionData, "flameToSmokeTransition", config.flameToSmokeTransition);
		explosionManager_->SetConfig(config);
	}

	if (action->contains("obstacles") && (*action)["obstacles"].is_array()) {
		auto obstacleIt = obstacles_.begin();
		for (const auto& obstacleData : (*action)["obstacles"]) {
			if (obstacleIt == obstacles_.end()) {
				break;
			}
			if (!(*obstacleIt)) {
				++obstacleIt;
				continue;
			}

			(*obstacleIt)->SetPosition(ReadVector3Json(obstacleData.value("position", json::array()), (*obstacleIt)->GetPosition()));
			(*obstacleIt)->SetRotation(ReadVector3Json(obstacleData.value("rotation", json::array()), (*obstacleIt)->GetRotation()));
			(*obstacleIt)->SetScale(ReadVector3Json(obstacleData.value("scale", json::array()), (*obstacleIt)->GetScale()));
			(*obstacleIt)->SetCollisionOffset(ReadVector3Json(obstacleData.value("collisionOffset", json::array()), (*obstacleIt)->GetCollisionOffset()));
			(*obstacleIt)->SetCollisionScale(ReadVector3Json(obstacleData.value("collisionScale", json::array()), (*obstacleIt)->GetCollisionScale()));
			(*obstacleIt)->SetCollisionEnabled(obstacleData.value("isCollisionEnabled", (*obstacleIt)->IsCollisionEnabled()));
			(*obstacleIt)->SetUseMeshCollider(obstacleData.value("useMeshCollider", (*obstacleIt)->IsUseMeshCollider()));
			(*obstacleIt)->Update();
			++obstacleIt;
		}
	}

	if (
		action->contains("enemies") && (*action)["enemies"].is_array()) {
		enemies_.clear();
		enemySpawns_.clear();

		for (const auto& enemyData : (*action)["enemies"]) {
			if (!enemyData.is_object()) {
				continue;
			}

			EnemySpawnData spawnData;
			spawnData.name = enemyData.value("name", "SavedEnemy");
			spawnData.position = ReadVector3Json(enemyData.value("position", json::array()), { 0.0f, 0.0f, 0.0f });
			spawnData.rotation = ReadVector3Json(enemyData.value("rotation", json::array()), { 0.0f, 0.0f, 0.0f });
			spawnData.isInitialSpawn = enemyData.value("initial", true);
			spawnData.reinforcementTriggerName = enemyData.value("reinforcementTrigger", "");
			spawnData.reinforcementDelayFrames = ReadJsonInt(enemyData, "reinforcementDelay", 0);
			enemySpawns_.push_back(spawnData);

			if (spawnData.isInitialSpawn) {
				EnemyFactory factory;
				if (auto enemy = factory.Create(spawnData, enemySpawns_.size() - 1, obstacles_)) {
					enemy->SetScale(ReadVector3Json(enemyData.value("scale", json::array()), enemy->GetScale()));
					enemies_.push_back(std::move(enemy));
				}
			}
		}
		enemySpawnManager_.Reset(enemySpawns_);
	}

	if (missileManager_) {
		missileManager_->Initialize(environmentRenderer_->GetParticleManager());
	}
	if (enemyBulletManager_) {
		enemyBulletManager_->Initialize();
	}

	if (!isDebugCameraActive_ && camera && player_) {
		Vector3* targetPos = nullptr;
		Vector3 enemyPos{};
		if (const Enemy* lockedEnemy = targetSelection_.GetLockedEnemy()) {
			enemyPos = lockedEnemy->GetPosition();
			targetPos = &enemyPos;
		}
		player_->UpdateCamera(camera.get(), targetPos);
		camera->Update();
	} else if (debugFlyCamera_) {
		debugFlyCamera_->CG2::Engine::Camera::Update();
	}

	CG2::Engine::Camera* activeCamera = isDebugCameraActive_
		? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get();
	if (player_) {
		player_->UpdateModel();
	}
	for (auto& enemy : enemies_) enemy->UpdateModel();
	for (auto& obstacle : obstacles_) obstacle->Update();
	if (missileManager_) {
		missileManager_->UpdateModels(activeCamera);
	}

	return true;
}

std::vector<const Enemy*> GamePlayScene::GetEditorEnemies() const {
	std::vector<const Enemy*> view;
	view.reserve(enemies_.size());
	for (const auto& enemy : enemies_) view.push_back(enemy.get());
	return view;
}

Boss* GamePlayScene::FindEditorBoss() {
	for (const auto& enemy : enemies_) {
		if (auto* boss = dynamic_cast<Boss*>(enemy.get()); boss && !boss->IsDead()) return boss;
	}
	return nullptr;
}

JammerEnemy* GamePlayScene::FindJammingTestEnemy() {
	for (const auto& enemy : enemies_) {
		if (auto* jammer = dynamic_cast<JammerEnemy*>(enemy.get());
			jammer && !jammer->IsDead() && jammer->IsStationaryTestMode()) return jammer;
	}
	return nullptr;
}
