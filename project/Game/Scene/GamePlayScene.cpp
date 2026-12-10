#include "GamePlayScene.h"
#include "SimulationSceneJsonEditor.h"
#include "SimulationActionLibrary.h"
#include "SimulationBossEditor.h"
#include "GamePlaySceneResourceInitializer.h"
#include "GameplayWorldRenderer.h"
#include "Game/Scene/ResultData.h"
#include "SimulationManager.h"
#include "MissilePresetManager.h"
#include "LockOnManager.h"
#include "GamePlaySceneHelpers.h"
#include "3D/ModelManager.h"
#include <Windows.h>
#include "engine/Graphics/DirectXCommon.h"
#include "engine/base/WinApp.h"
#include "2D/SpriteCommon.h"
#include "3D/Object3dCommon.h"
#include "engine/Input/Input.h"
#include "engine/Debug/ImGuiManager.h"
#include "engine/Resource/TextureManager.h"
#include <externals/imgui/imgui.h>
#include "engine/Camera/FlyCamera.h"
#include "engine/Graphics/PostEffect.h"
#include "engine/Scene/SceneManager.h"
#include "Game/Scene/StageLoader.h"
#include "engine/Utility/StageValidation.h"
#include "externals/json.hpp"
#include "Game/editor/EditorReceiver.h"
#include "Game/enemy/Boss.h"
#include "Game/base/GameSettings.h"
#include "Game/Scene/TitleScene.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <shellapi.h>

using json = nlohmann::json;

namespace {
	constexpr char kSongParticleGroup[] = "songSparkle";
	constexpr char kSpeedRushParticleGroup[] = "lowAltitudeSpeedRush";
}

GamePlayScene::GamePlayScene(Mode mode)
	: mode_(mode) {
}

void GamePlayScene::SetCinematicLockOnCameraEnabled(bool enabled) {
	if (cameraManager_) {
		cameraManager_->SetCinematicLockOnEnabled(enabled);
	}
}

bool GamePlayScene::IsCinematicLockOnCameraEnabled() const {
	return cameraManager_ && cameraManager_->IsCinematicLockOnEnabled();
}

void GamePlayScene::ResetCinematicLockOnCamera() {
	if (cameraManager_) {
		cameraManager_->ResetCinematicCamera();
	}
}

GameplayBalanceMissileSettings GamePlayScene::CollectGameplayBalanceMissileSettings() const {
	GameplayBalanceMissileSettings missileSettings{};
	missileSettings.normalSpeed = missileNormalSpeed;
	missileSettings.normalHomingStrength = missileNormalHomingStrength;
	missileSettings.normalScale = missileNormalScale;
	missileSettings.normalCollisionRadius = missileNormalCollisionRadius;
	missileSettings.normalLifeTime = missileNormalLifeTime;
	missileSettings.homingSpeed = missileSpeed;
	missileSettings.homingStrength = missileHomingStrength;
	missileSettings.homingScale = missileHomingScale;
	missileSettings.homingCollisionRadius = missileHomingCollisionRadius;
	missileSettings.homingTrailWidth = missileTrailWidth;
	missileSettings.homingLifeTime = missileLifeTime;
	missileSettings.muzzleOffset = missileMuzzleOffset;
	return missileSettings;
}

void GamePlayScene::ApplyGameplayBalanceMissileSettings(const GameplayBalanceMissileSettings& requested) {
	GameplayBalanceMissileSettings missileSettings = requested;
	GameplayBalanceSettingsManager::ClampMissileSettings(missileSettings);
	missileNormalSpeed = missileSettings.normalSpeed;
	missileNormalHomingStrength = missileSettings.normalHomingStrength;
	missileNormalScale = missileSettings.normalScale;
	missileNormalCollisionRadius = missileSettings.normalCollisionRadius;
	missileNormalLifeTime = missileSettings.normalLifeTime;
	missileSpeed = missileSettings.homingSpeed;
	missileHomingStrength = missileSettings.homingStrength;
	missileHomingScale = missileSettings.homingScale;
	missileHomingCollisionRadius = missileSettings.homingCollisionRadius;
	missileTrailWidth = missileSettings.homingTrailWidth;
	missileLifeTime = missileSettings.homingLifeTime;
	missileMuzzleOffset = missileSettings.muzzleOffset;
}

void GamePlayScene::CaptureGameplayBalanceDefaults() {
	gameplayBalanceSettings_.CaptureDefaults(player_.get());
}

void GamePlayScene::ApplyGameplayBalanceSettings() {
	GameplayBalanceMissileSettings missileSettings = CollectGameplayBalanceMissileSettings();
	gameplayBalanceSettings_.Apply(player_.get(), &missileSettings);
	ApplyGameplayBalanceMissileSettings(missileSettings);
	if (enemyBulletManager_) {
		const auto& balance = gameplayBalanceSettings_.Get();
		enemyBulletManager_->SetDamageSettings({
			balance.enemyNormalBulletDamage, balance.enemyHomingBulletDamage,
			balance.enemyGroundBeamDamage, balance.enemyHeavyCannonDamage,
			balance.enemyBossGroundBeamDamage, balance.enemyBossBeamDamage });
	}
}

bool GamePlayScene::LoadGameplayBalanceSettings() {
	GameplayBalanceMissileSettings missileSettings = CollectGameplayBalanceMissileSettings();
	if (!gameplayBalanceSettings_.Load(kGameplayBalanceSettingsPath, player_.get(), &missileSettings)) {
		return false;
	}
	ApplyGameplayBalanceMissileSettings(missileSettings);
	ApplyGameplayBalanceSettings();
	return true;
}

bool GamePlayScene::SaveGameplayBalanceSettings() const {
	const GameplayBalanceMissileSettings missileSettings = CollectGameplayBalanceMissileSettings();
	return gameplayBalanceSettings_.Save(kGameplayBalanceSettingsPath, &missileSettings);
}

void GamePlayScene::BeginTitleLaunch() {
	if (!IsTitleBackgroundMode() || !player_ || titleLaunchState_.IsActive()) {
		return;
	}

	titleLaunchState_.Start(player_->GetPosition(), player_->GetForwardVector());
}

void GamePlayScene::ActivateFromWarp() {
	mode_ = Mode::Gameplay;
	sessionFlowController_.ActivateFromWarp({
		camera.get(), player_.get(), [this] { PrepareStageObstacles(); },
		&titleLaunchState_, &titleBackgroundEnemyState_, &introBoostState_,
		&gameOverSequence_, &combatAlertState_, &damageFeedbackState_,
		&bossClearSequence_, &pauseMenuState_,
		&tutorialController_, &tutorialProgress_, &tutorialGoalMarker_,
		[this]() { ReloadSceneJson(); },
		[this]() { ApplyAudioSettings(); },
		[this]() { ResetWarpSessionProgress(); },
	});
}

bool GamePlayScene::TryConsumeAmmo(MissileType type) {
	// シールド判定を何度でも確認できるよう、テストアリーナでは弾倉・再装填を無効化する。
	// 通常プレイの弾数設定には一切影響しない。
	if (IsDebugTestArenaMode()) {
		return true;
	}
	// 歌が有効な間は、全武器の弾倉を消費せず発射を許可する。
	// 弾倉を毎フレーム補充する方式ではリロード中の武器が撃てないため、
	// 消費処理そのものを通さないことで本当の無限弾にする。
	if (songState_.IsActive()) {
		return true;
	}
	if (!ammoManager_) {
		return false;
	}
	if (ammoManager_->TryConsume(type)) {
		return true;
	}

	const bool isNormal = type == MissileType::Normal;
	const bool isReloading = isNormal ? ammoManager_->IsNormalReloading() : ammoManager_->IsHomingReloading();
	if (isReloading) {
		// 複数ロックで複数回呼ばれても、表示時間を同じ長さへ戻すだけにする。
		combatAlertState_.TriggerReloadWarning(!isNormal);
	}
	return false;
}

void GamePlayScene::UpdateAutoReload() {
	if (ammoManager_) ammoManager_->UpdateAutoReload();
}

bool GamePlayScene::TryFireShieldCollisionTestAtGameViewClick(CG2::Engine::Camera* activeCamera) {
#ifdef ENABLE_IMGUI
	if (!IsDebugTestArenaMode() || !debugTestEnableShieldCollisionProjectileTest_ ||
		!activeCamera || !missilePresetManager_ || !player_) {
		return false;
	}

	Vector2 gameViewMousePosition{};
	float gameViewWidth = 0.0f;
	float gameViewHeight = 0.0f;
	const bool isImGuiGameView = CG2::Engine::ImGuiManager::IsVisible() && ImGui::GetCurrentContext() != nullptr;
	if (isImGuiGameView) {
		if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
			!CG2::Engine::FlyCamera::GetGameViewMousePos(ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y, gameViewMousePosition)) {
			return false;
		}
		CG2::Engine::FlyCamera::GetGameViewSize(gameViewWidth, gameViewHeight);
	} else {
		// ImGuiを閉じた実行画面でも、ウィンドウ内の左クリックで同じ検証弾を撃てる。
		if (!CG2::Engine::Input::GetInstance()->TriggerMouseButton(0)) {
			return false;
		}
		POINT mousePosition{};
		if (!CG2::Engine::Input::GetInstance()->GetMouseClientPosition(mousePosition)) {
			return false;
		}
		gameViewMousePosition = { static_cast<float>(mousePosition.x), static_cast<float>(mousePosition.y) };
		gameViewWidth = static_cast<float>(CG2::Engine::WinApp::GetClientWidth());
		gameViewHeight = static_cast<float>(CG2::Engine::WinApp::GetClientHeight());
	}
	if (gameViewWidth <= 0.0f || gameViewHeight <= 0.0f) {
		return true;
	}

	Boss* boss = nullptr;
	for (const auto& enemy : enemies_) {
		if (auto* candidate = dynamic_cast<Boss*>(enemy.get()); candidate && !candidate->IsDead()) {
			boss = candidate;
			break;
		}
	}
	if (!boss) {
		if (uiManager_) uiManager_->SetBossTuningMessage("ボスがいないため、プレイヤー弾を発射できません。");
		return true;
	}

	const Ray ray = CG2::Engine::MyMath::ScreenToRay(gameViewMousePosition, gameViewWidth, gameViewHeight,
		CG2::Engine::MyMath::Inverse(activeCamera->GetViewProjectionMatrix()));
	// クリックした画面上の場所がボスを通る時は、最初に交差する面を狙う。
	// 外した場合も、ボスまでの距離にある同じレイ上の点へ発射するため、狙いを確認しやすい。
	Sphere bossSphere{};
	bossSphere.center = boss->GetBodyLockOnPosition();
	bossSphere.radius = boss->GetCollisionRadius();
	float targetDistance = 0.0f;
	if (!CG2::Engine::MyMath::IntersectRaySphere(ray, bossSphere, &targetDistance)) {
		const Vector3 offset = CG2::Engine::MyMath::Subtract(boss->GetBodyLockOnPosition(), ray.origin);
		targetDistance = (std::max)(8.0f, CG2::Engine::MyMath::Length(offset));
	}
	const Vector3 targetPoint = CG2::Engine::MyMath::Add(ray.origin, CG2::Engine::MyMath::Multiply(targetDistance, ray.direction));
	const bool fired = missilePresetManager_->FirePlayerMissile(MissileType::Normal, nullptr, 0.0f, false, &targetPoint);
	if (uiManager_) {
		uiManager_->SetBossTuningMessage(fired
			? "クリック位置へプレイヤー通常弾を発射しました。選択中のシールド判定を確認してください。"
			: "プレイヤー通常弾を発射できませんでした。");
	}
	return true;
#else
	(void)activeCamera;
	return false;
#endif
}

void GamePlayScene::ClearEnemyReferences(Enemy* enemy) {
	if (!enemy) {
		return;
	}

	if (targetSelection_.GetLockedEnemy() == enemy) {
		ResetCinematicLockOnCamera();
	}
	targetSelection_.ClearEnemy(enemy);
	multiLockChargeState_.RemoveTargetsByEnemy(enemy);
	playerWeaponController_.RemoveSpecialLockTarget(enemy);
	if (missileManager_) {
		missileManager_->ClearTarget(enemy);
	}
}

void GamePlayScene::ClearAllEnemyReferences() {
	targetSelection_.ClearAll();
	multiLockChargeState_.ClearTargets();
	playerWeaponController_.ClearSpecialLockTargets();
	ResetCinematicLockOnCamera();
	if (missileManager_) {
		missileManager_->ClearAllTargets();
	}
}

void GamePlayScene::Initialize() {

	boundaryShieldSettings_.Load(kBoundaryShieldSettingsPath, nullptr);
	tutorialRequirements_.Load(kTutorialRequirementsPath);

	camera = std::make_unique<CG2::Engine::Camera>();
	ammoManager_ = std::make_unique<AmmoManager>();
	uiManager_ = std::make_unique<GamePlayUIManager>(this);
	environmentRenderer_ = std::make_unique<EnvironmentRenderer>();
	environmentRenderer_->Initialize();
	camera->SetRotate({ 0.0f,0.0f,0.0f });
	camera->SetTranslate({ 0.0f,0.0f,-10.0f });
	CG2::Engine::Object3dCommon::GetInstance()->SetDefaultCamera(camera.get());


	sprite = std::make_unique<CG2::Engine::Sprite>();
	sprite->Initialize(CG2::Engine::SpriteCommon::GetInstance() , "resources/uvChecker.png");
	overlayCoordinator_.Initialize();
	warpFadeInAlpha_ = 1.0f;
	CG2::Engine::TextureManager::GetInstance()->LoadTexture("resources/gameplay_controls.png");
	controlsGuideSprite_ = std::make_unique<CG2::Engine::Sprite>();
	controlsGuideSprite_->Initialize(CG2::Engine::SpriteCommon::GetInstance(), "resources/gameplay_controls.png");
	specialAttackState_.Reset();
	songState_.Reset();
	playerWeaponController_.Reset();
	tutorialController_.Reset(false);
	tutorialProgress_.Reset();
	ammoManager_->Initialize();

	boundaryShieldRenderer_.Initialize();

	auto debugResources = GamePlaySceneResourceInitializer::CreateBaseModelsAndPrimitives();
	myShere = std::move(debugResources.sphere);
	myBox = std::move(debugResources.box);
	myModelObject = std::move(debugResources.animatedCube);
	animationData = std::move(debugResources.animationData);
	skeleton = std::move(debugResources.skeleton);
	skeletonLinesObject = std::move(debugResources.skeletonLinesObject);
	missileTrail = std::move(debugResources.missileTrail);
	trailObject = std::move(debugResources.trailObject);

	debugColliderRenderer_.Initialize();
	debugFlyCamera_ = GamePlaySceneResourceInitializer::CreateDebugCamera();
	isDebugCameraActive_ = false;
	GamePlaySceneResourceInitializer::InitializeParticleGroups(
		environmentRenderer_->GetParticleManager(), kSongParticleGroup, kSpeedRushParticleGroup);

	audioController_.Initialize(IsTitleBackgroundMode(), songState_.IsActive());

	// 歌の残像はノズルの炎と共有せず、胴体と両翼端の飛行履歴を別々に保持する。
	songFlightTrailRenderer_.Initialize();
	bossClearSequence_.Initialize();
	enemyDefeatEffectController_.InitializeModel();

	auto combatResources = GamePlaySceneResourceInitializer::CreateCombatManagers(kPlayerModelName, environmentRenderer_->GetParticleManager());
	player_ = std::move(combatResources.player);
	missileManager_ = std::move(combatResources.missileManager);
	explosionManager_ = std::move(combatResources.explosionManager);
	enemyBulletManager_ = std::move(combatResources.enemyBulletManager);
	cameraManager_ = std::move(combatResources.cameraManager);

	boundaryShieldSettings_.Apply(player_.get());
	CaptureGameplayBalanceDefaults();
	LoadGameplayBalanceSettings();
	ApplyGameplayBalanceSettings();
	enemies_.clear();

	simulationManager_ = std::make_unique<SimulationManager>(this, SimulationManager::ContextFactories{
		[this] { return MakeSceneJsonContext(); },
		[this] { return MakeActionContext(); },
		[this] { return MakeBossEditorContext(); },
	});
	simulationManager_->LoadBossThrusterSettings("resources/boss_thruster_settings.json", false);
	missilePresetManager_ = std::make_unique<MissilePresetManager>(MissilePresetSceneContext{
		player_.get(),
		ammoManager_.get(),
		missileManager_.get(),
		[this] { return CollectGameplayBalanceMissileSettings(); },
		[this](const GameplayBalanceMissileSettings& settings) { ApplyGameplayBalanceMissileSettings(settings); },
		[this](MissileType type) { return MakeMissileTuning(type); },
		[this](MissileType type) { return TryConsumeAmmo(type); },
		[this]() {
			if (uiManager_) {
				uiManager_->DrawAmmoSettingsUI(ammoManager_.get());
			}
		},
	});
	lockOnManager_ = std::make_unique<LockOnManager>(LockOnSceneContext{
		player_.get(),
		[this] { return CG2::Engine::ObjectView<const Enemy>(enemies_); },
		[this](const Enemy* enemy) { NotifyEnemyLocked(enemy); },
		&targetSelection_,
		&multiLockChargeState_,
		missilePresetManager_.get(),
		&tutorialController_,
		&tutorialProgress_,
		[this]() { return IsTitleBackgroundMode(); },
		[this]() { ResetCinematicLockOnCamera(); },
	});


	gameOverSequence_.Reset();
	combatAlertState_.Reset();
	damageFeedbackState_.Reset();
	bossClearSequence_.Reset();
	defeatedEnemyCount_ = 0;
	gameplayElapsedFrames_ = 0;
	pauseMenuState_.Reset();
	returnToTitleTransition_.Reset();
	attractDemoController_.Reset(IsAttractDemoMode() && TitleScene::ShouldPlayClearCinematicDemo());
	// 通常のゲーム起動では、編集ツールの再生ボタンを押さなくても最初から操作できる。
	isEditorPreviewPlaying_ = true;

	ReloadSceneJson();
	// タイトル背景では、ステージ上の PLAYER 向きを一度表示せず、最初の描画から
	// 自動飛行コースの位置・姿勢にする。
	if (IsTitleBackgroundMode() && player_) {
		gameplayModeController_.PrimeTitleBackgroundPlayer(*player_, obstacles_);
	}
	sessionFlowController_.ApplyInitialStageTransition({
		IsAutoFlightMode(), IsAttractDemoMode(), player_.get(),
		&tutorialController_, &tutorialProgress_, &tutorialGoalMarker_,
		&warpExitPresentation_, &introBoostState_,
		[this]() { ClearCombatants(); },
	});
	if (IsAttractDemoMode() && player_) {
		// タイトル背景の周回軌道ではなく、通常ステージに置かれたPLAYERの
		// 進行方向を使う。敵構成と攻撃もゲームプレイのものをそのまま使う。
		attractDemoController_.InitializeFlightDirection(player_->GetForwardVector());
	}

	warpExitPresentation_.InitializeGateObjects();
	GamePlaySceneResourceInitializer::PrimeStageStart(player_.get(), camera.get(), obstacles_);
	if (IsDebugTestArenaMode() && simulationManager_) {
		// タイトルの開発用シーン切替から入った時だけ、初期化済みの通常ステージ上へ検証構成を作る。
		simulationManager_->StartDebugTestArena();
	}
}

void GamePlayScene::SetDebugCameraActive(bool isActive) {
	if (isDebugCameraActive_ == isActive) {
		return;
	}

	isDebugCameraActive_ = isActive;
	ResetCinematicLockOnCamera();
	if (isDebugCameraActive_) {
		ResetDebugCameraToStageOverview();
		CG2::Engine::Object3dCommon::GetInstance()->SetDefaultCamera(debugFlyCamera_.get());
		OutputDebugStringA("[DebugCamera] ON: FlyCamera\n");
	} else {
		CG2::Engine::Object3dCommon::GetInstance()->SetDefaultCamera(camera.get());
		OutputDebugStringA("[DebugCamera] OFF: Player Camera\n");
	}
}

void GamePlayScene::ResetDebugCameraToPlayer() {
	debugEditorController_.ResetCameraToPlayer(debugFlyCamera_.get(), camera.get(), player_.get());
}

void GamePlayScene::ResetDebugCameraToStageOverview() {
	debugEditorController_.ResetCameraToStageOverview(debugFlyCamera_.get(), camera.get(), player_.get(), obstacles_);
}

void GamePlayScene::ReloadSceneJson() {
	if (!stageReloadController_.Reload(
		IsAutoFlightMode(),
		player_.get(),
		enemies_,
		obstacles_,
		enemySpawns_,
		bossEncounterState_,
		enemySpawnManager_,
		enemyEventManager_,
		titleBackgroundEnemyState_,
		lockOnManager_.get(),
		[this]() { ClearAllEnemyReferences(); })) {
		return;
	}
	enemyDefeatEffectController_.Clear();

	// StageLoader はゲーム状態だけを更新する。描画モデルは古い座標・姿勢のまま
	// 1 フレーム描かれ得るため、タイトル復帰・ゲーム開始を含めて即座に同期する。
	if (player_) {
		player_->UpdateModel(false, false);
	}
}

void GamePlayScene::ResetEditorPreview() {
	sessionFlowController_.ResetEditorPreview({
		kPlayerModelName,
		isDebugCameraActive_,
		[this] { SetEditorPreviewPlaying(false); },
		camera.get(),
		player_.get(),
		environmentRenderer_ ? environmentRenderer_->GetParticleManager() : nullptr,
		missileManager_.get(),
		enemyBulletManager_.get(),
		explosionManager_.get(),
		lockOnManager_.get(),
		&targetSelection_,
		&tutorialController_,
		&gameOverSequence_,
		&combatAlertState_,
		&damageFeedbackState_,
		&bossClearSequence_,
		&enemyDefeatEffectController_,
		[this]() { ClearAllEnemyReferences(); },
		[this]() { ReloadSceneJson(); },
	});
}

MissileTuning GamePlayScene::MakeMissileTuning(MissileType type) const {
	MissileTuning tuning;
	if (type == MissileType::Normal) {
		tuning.speed = missileNormalSpeed;
		// ロックオン中の通常弾だけに使う、見た目を崩さない弱い追尾力。
		tuning.homingStrength = missileNormalHomingStrength;
		tuning.scale = missileNormalScale;
		tuning.collisionRadius = missileNormalCollisionRadius;
		tuning.trailWidth = 0.0f;
		tuning.lifeTime = missileNormalLifeTime;
		tuning.damageMultiplier = static_cast<float>(gameplayBalanceSettings_.Get().playerNormalBulletDamage);
		if (player_) {
			tuning.damageMultiplier *= player_->GetModeParams(player_->GetCurrentMode()).normalDamageMultiplier;
		}
		return tuning;
	}

	tuning.speed = missileSpeed;
	tuning.homingStrength = missileHomingStrength;
	tuning.scale = missileHomingScale;
	tuning.collisionRadius = missileHomingCollisionRadius;
	tuning.trailWidth = missileTrailWidth;
	tuning.lifeTime = missileLifeTime;
	tuning.damageMultiplier = static_cast<float>(gameplayBalanceSettings_.Get().playerHomingBulletDamage);
	return tuning;
}

void GamePlayScene::Finalize() {
	audioController_.Finalize();

	if (CG2::Engine::PostEffect::GetInstance()) {
		CG2::Engine::PostEffect::GetInstance()->SetEffectType(0);
	}

	EditorReceiver::GetInstance()->Finalize();
}

bool GamePlayScene::IsPauseBlockedByCinematic() const {
	return IsTitleBackgroundMode() ||
		gameOverSequence_.IsActive() ||
		bossClearSequence_.IsActive() ||
		bossEncounterState_.IsIntroActive() ||
		warpExitPresentation_.IsActive() ||
		introBoostState_.IsActive() ||
		returnToTitleTransition_.IsActive();
}

void GamePlayScene::CancelPauseForCinematic() {
	sessionFlowController_.CancelPauseForCinematic(pauseMenuState_, songState_.IsActive(), audioController_);
}

bool GamePlayScene::UpdatePauseMenu(bool canUseKeyboardInput) {
	return sessionFlowController_.UpdatePauseMenu({
		IsPauseBlockedByCinematic(),
		canUseKeyboardInput,
		songState_.IsActive(),
		&pauseMenuState_,
		&audioController_,
		&returnToTitleTransition_,
	});
}

void GamePlayScene::ApplyAudioSettings() {
	audioController_.ApplySettings(IsTitleBackgroundMode(), songState_.IsActive());
}

void GamePlayScene::Update() {
	ApplyAudioSettings();
	combatAlertState_.Update();
	CG2::Engine::Camera* activeCamera = isDebugCameraActive_ ? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get();
	if (activeCamera) {
		CG2::Engine::Object3dCommon::GetInstance()->SetDefaultCamera(activeCamera);
	}

	if (warpFadeInAlpha_ > 0.0f) {
		warpFadeInAlpha_ -= 1.0f / 35.0f;
		if (warpFadeInAlpha_ <= 0.0f) {
			warpFadeInAlpha_ = 0.0f;
		}
	}

	if (EditorReceiver::GetInstance()->Update(player_.get(), enemies_, obstacles_, enemySpawns_)) {
		// エディタからの差し替えでは敵リスト全体が再生成されるため、生ポインタの参照を残さない。
		ClearAllEnemyReferences();
		// Blenderで設定された初期スポーン設定(isInitialSpawn)をそのまま尊重する
	}

	const GameplayRunMode runMode = IsTitleBackgroundMode()
		? GameplayRunMode::TitleBackground
		: (IsAttractDemoMode() ? GameplayRunMode::AttractDemo : GameplayRunMode::Gameplay);
	const GameplayInputPermissions inputPermissions = gameplayModeController_.EvaluateInputPermissions(
		runMode, IsImGuiKeyboardCaptureActive(), IsImGuiMouseCaptureActive());
	const bool canUseKeyboardInput = inputPermissions.canUseKeyboardInput;
	const bool canUsePlayerInput = inputPermissions.canUsePlayerInput;
	// アトラクトデモは、演出中・撃破演出中を問わず TAB で即座にタイトルへ戻れる。
	if (IsAttractDemoMode() && CG2::Engine::Input::GetInstance()->TriggerKey(DIK_TAB)) {
		TitleScene::StopAttractDemo();
		TitleScene::SetPendingFadeIn(true);
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("TITLE");
		return;
	}
	// ポーズメニューからの通信切断・システムシャットダウン演出進行中
	if (returnToTitleTransition_.IsActive()) {
		UpdateReturnToTitleTransition();
		return;
	}

	if (UpdatePauseMenu(canUseKeyboardInput)) {
		return;
	}

	if (canUseKeyboardInput && CG2::Engine::Input::GetInstance()->TriggerKey(DIK_0)) {
		OutputDebugStringA("HIt 0\n");
	}

	if (!pauseMenuState_.IsPaused() && canUseKeyboardInput && CG2::Engine::Input::GetInstance()->TriggerKey(DIK_R)) {
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
		return;
	}

	// ==========================================

	// ==========================================
	if (IsAttractDemoMode() && !gameOverSequence_.IsActive()) {
		attractDemoController_.UpdateSequence(
			player_.get(), enemies_, enemySpawns_, enemySpawnManager_, bossEncounterState_,
			[this]() { ClearAllEnemyReferences(); });
	}

	const bool isBossClearSequenceActive = bossClearSequence_.IsActive();
	if (isBossClearSequenceActive) {
		// ボス撃破と ESC が同フレームでも、墜落・爆散シーケンスを必ず進行させる。
		CancelPauseForCinematic();
		CG2::Engine::ParticleManager* particles = environmentRenderer_ ? environmentRenderer_->GetParticleManager() : nullptr;
		if (bossClearSequence_.Update(
				pauseMenuState_.IsPaused(),
				enemies_,
				obstacles_,
				player_.get(),
				explosionManager_.get(),
				particles,
				[this](Enemy* enemy) { ClearEnemyReferences(enemy); })) {
			CG2::Engine::SceneManager::GetInstance()->SetMissionResult({ MissionResultOutcome::Clear, defeatedEnemyCount_, player_ ? player_->GetHP() : 0, gameplayElapsedFrames_,
				IsAttractDemoMode() });
			CG2::Engine::SceneManager::GetInstance()->ChangeScene("CLEAR");
			return;
		}
	}

	bool shouldUpdateGame = !pauseMenuState_.IsPaused() && !isBossClearSequenceActive;
	if (updateCoordinator_.UpdateGameOverPhase({
			IsTitleBackgroundMode(),
			IsAttractDemoMode(),
			attractDemoController_.IsClearCinematic(),
			isBossClearSequenceActive,
			defeatedEnemyCount_,
			gameplayElapsedFrames_, [this] { AdvanceGameplayClock(); },
			player_.get(),
			explosionManager_.get(),
			environmentRenderer_ ? environmentRenderer_->GetParticleManager() : nullptr,
			&audioController_,
			&gameOverSequence_,
			&tutorialController_,
			&playerFlightEffectController_,
			&damageFeedbackState_,
			[this]() { CancelPauseForCinematic(); },
		}, shouldUpdateGame)) {
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("GAMEOVER");
	}

	const bool isMouseLookActive = gameplayModeController_.ShouldClipMouseCursor(
		runMode, gameOverSequence_.IsActive(), returnToTitleTransition_.IsActive(),
		shouldUpdateGame, canUsePlayerInput, CG2::Engine::ImGuiManager::IsVisible());
	const GameplayBalanceSettings& cursorBalance = gameplayBalanceSettings_.Get();
	CG2::Engine::Input::GetInstance()->SetCenteredAimCursorArea(
		runMode == GameplayRunMode::Gameplay && player_ && player_->GetCurrentMode() == PlayerMode::Fighter &&
		player_->GetFighterMouseMode() == Player::FighterMouseMode::VirtualStick,
		cursorBalance.fighterCursorWidthRatio, cursorBalance.fighterCursorHeightRatio);
	CG2::Engine::Input::GetInstance()->SetMouseCursorClipEnabled(isMouseLookActive);

	// 上部ツールバーの「再生／編集に戻す」は、通常ゲーム画面と
	// シミュレーション画面のどちらでも共通の停止スイッチとして扱う。
	// 以前は通常ゲーム画面ではこのフラグを無視していたため、
	// 「編集モード（停止中）」でもゲームだけ進行してしまっていた。
	shouldUpdateGame = shouldUpdateGame && isEditorPreviewPlaying_;
	// ボス出現の警告中は一時停止と同様にゲーム進行を止める。ただしフレーム数は
	// 通常のゲーム進行時だけ減らし、ポーズ中に演出が消えないようにする。
	if (shouldUpdateGame && bossEncounterState_.IsIntroActive()) {
		bossEncounterState_.AdvanceIntro();
	}
	const bool isBossIntroSequenceActive = bossEncounterState_.IsIntroActive();
	const GameplayFrameUpdatePolicy framePolicy = gameplayModeController_.EvaluateFrameUpdatePolicy({
		shouldUpdateGame,
		isBossIntroSequenceActive,
		warpExitPresentation_.IsActive(),
		introBoostState_.IsActive(),
		gameOverSequence_.IsActive(),
		canUseKeyboardInput,
		canUsePlayerInput,
	});
	const bool updateSelectedPlayer = framePolicy.updateSelectedPlayer;
	// 停止したテストアリーナでは、ボスAIを再生せずに発射済みプレイヤー弾だけ進める。
	const bool updateShieldCollisionTestProjectiles = IsDebugTestArenaMode() &&
		debugTestEnableShieldCollisionProjectileTest_;
	const bool updateSelectedMissiles = framePolicy.updateSelectedMissiles || updateShieldCollisionTestProjectiles;
	const bool updateSelectedEnemies = framePolicy.updateSelectedEnemies;
	const bool updateSelectedParticles = framePolicy.updateSelectedParticles || updateShieldCollisionTestProjectiles;
	const bool allowWeaponInput = framePolicy.allowWeaponInput;
	const bool allowLockOnBehavior = framePolicy.allowLockOnBehavior;
	const bool updateAnimationPreview = framePolicy.updateAnimationPreview;

	CG2::Engine::ParticleManager* particleManager = environmentRenderer_ ? environmentRenderer_->GetParticleManager() : nullptr;

	playerWeaponController_.UpdateSpecialAndSong({
		shouldUpdateGame, canUsePlayerInput && allowWeaponInput, gameOverSequence_.IsActive(),
		&gameplayBalanceSettings_.Get(), player_.get(), activeCamera, &enemies_, &targetSelection_,
		ammoManager_.get(), missilePresetManager_.get(), particleManager,
		&songFlightTrailRenderer_, &specialAttackState_, &songState_,
		&audioController_,
	});

	updateCoordinator_.UpdateDebugAnimationAndBones({
		playAnimation, updateAnimationPreview, enableSkinning, showBones, showModel, modelScale,
		[this](bool advance) { UpdateDebugAnimationPose(advance); }, myBox.get(), myModelObject.get(), skeletonLinesObject.get(),
		&skeleton, player_.get(), simulationManager_.get(),
	});

	activeCamera = isDebugCameraActive_ ? static_cast<CG2::Engine::Camera *>(debugFlyCamera_.get()) : camera.get();
	lockOnManager_->UpdateLockOn(activeCamera, allowLockOnBehavior);

	gameplayModeController_.UpdatePlayerForMode({
		runMode, updateSelectedPlayer, canUseKeyboardInput, shouldUpdateGame, isEditorPreviewPlaying_,
		player_.get(), &obstacles_, targetSelection_.GetLockedEnemy(), lockOnManager_.get(),
		&titleLaunchState_, &attractDemoController_, &warpExitPresentation_, &introBoostState_, particleManager,
	});

	if (UpdateEnemyAndWavePhase(updateSelectedEnemies, particleManager)) {
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("CLEAR");
		return;
	}

	if (!(IsDebugTestArenaMode() && debugTestEnableShieldCollisionProjectileTest_)) {
		debugEditorController_.UpdateBossEditorPartSelection(
			isDebugCameraActive_ ? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get(),
			isEditorPreviewPlaying_, uiManager_.get(), enemies_);
	}

	updateCoordinator_.UpdateSceneCamera({
		isDebugCameraActive_, canUseKeyboardInput, IsAutoFlightMode(),
		gameplayModeController_.GetTitleBackgroundFrame(),
		camera.get(), debugFlyCamera_.get(), player_.get(), &obstacles_,
		&cinematicCameraCoordinator_, &gameOverSequence_, &bossClearSequence_,
		&titleLaunchState_, &targetSelection_, lockOnManager_.get(),
		&warpExitPresentation_, cameraManager_.get(), &debugEditorController_,
		uiManager_.get(), simulationManager_.get(),
	});
	TryFireShieldCollisionTestAtGameViewClick(
		isDebugCameraActive_ ? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get());

	playerFlightEffectController_.UpdateAfterPlayerMovement({
		shouldUpdateGame, gameOverSequence_.IsActive(), IsTitleBackgroundMode(), gameplayElapsedFrames_,
		&gameplayBalanceSettings_.Get(), player_.get(), activeCamera, particleManager,
		&songState_, &songFlightTrailRenderer_, &warpExitPresentation_, &obstacles_,
	});

	for (CG2::Engine::Object3d *object3d : objects) {
		object3d->Update();
	}

	sprite->SetSize({ 300.0f, 300.0f });

	playerWeaponController_.UpdateWeaponInput({
		allowWeaponInput, gameOverSequence_.IsActive(), player_.get(), activeCamera,
		targetSelection_.GetLockedEnemy(), targetSelection_.GetAimAssistEnemy(),
		lockOnManager_.get(), missilePresetManager_.get(),
		&specialAttackState_, &multiLockChargeState_, &tutorialController_, &tutorialProgress_,
	});

	updateCoordinator_.UpdateMissilesAndHitEffects({
		updateSelectedMissiles, shouldUpdateGame, isBossClearSequenceActive, updateSelectedParticles,
		uiManager_ && uiManager_->IsDestructionEffectPreviewActive(),
		activeCamera, &enemies_, &obstacles_,
		missileManager_.get(), explosionManager_.get(), particleManager, &enemyDefeatEffectController_,
	});

	debugColliderRenderer_.Update({
		showDebugColliders, true, true, showSideShieldCollisionComparison_,
		uiManager_ ? uiManager_->GetCurrentSimulationTarget() : 0,
		player_.get(), &obstacles_, &enemies_, targetSelection_.GetLockedEnemy(),
		missileManager_.get(), enemyBulletManager_.get(),
		IsDebugTestArenaMode() && debugTestEnableShieldCollisionProjectileTest_,
	});

	if (environmentRenderer_) {
		// 編集モード停止中は、パーティクル・UVスクロールを含む環境演出も止める。
		const bool updateEnvironment = shouldUpdateGame || isBossClearSequenceActive ||
			(gameOverSequence_.IsActive() && gameOverSequence_.GetFrame() % 5 == 0) ||
			(uiManager_ && uiManager_->IsDestructionEffectPreviewActive());
		environmentRenderer_->Update(activeCamera, updateEnvironment);
	}
	// テストアリーナを停止していても、手動展開中のシールド膜だけは揺らぎを確認できるようにする。
	if (IsDebugTestArenaMode() && !shouldUpdateGame) {
		for (const auto& enemy : enemies_) {
			if (auto* boss = dynamic_cast<Boss*>(enemy.get())) {
				boss->AdvanceSideShieldPreviewVisual();
			}
		}
	}

	UpdateTutorial();

#ifdef ENABLE_IMGUI
	// タイトルは GamePlayScene を背景として使う。ゲーム専用の編集／Simulation UI を
	// ここで描くと、ポーズからタイトルへ戻った後にも本編のパネルだけが残る。
	if (uiManager_ && !IsTitleBackgroundMode() && !returnToTitleTransition_.IsActive()) {
		GamePlayUIManager::EditorPanels panels{};
		panels.toolbar.isBossBattleActive = FindEditorBoss() != nullptr;
		panels.toolbar.isEditorPreviewPlaying = isEditorPreviewPlaying_;
		panels.toolbar.setEditorPreviewPlaying = [this](bool playing) { SetEditorPreviewPlaying(playing); };
		panels.toolbar.readEditorPreviewPlaying = [this] { return IsEditorPreviewPlaying(); };
		panels.toolbar.resetEditorPreview = [this] { ResetEditorPreview(); };
		panels.boss.enemySpawns = enemySpawns_;
		panels.boss.enemyEventManager = &enemyEventManager_;
		panels.boss.simulationManager = simulationManager_.get();
		panels.boss.findActiveBoss = [this] { return FindEditorBoss(); };
		panels.boss.addReinforcement = [this](size_t trigger, size_t target, int delay) { AddEditorReinforcement(trigger, target, delay); };
		panels.placement.enemySpawns = enemySpawns_;
		for (const auto& obstacle : obstacles_) {
			panels.placement.obstacles.push_back({ obstacle->GetPosition(), obstacle->GetCollisionOffset(),
				obstacle->GetCollisionScale(), obstacle->IsCollisionEnabled(), obstacle->IsUseMeshCollider() });
		}
		panels.placement.updateSpawnTransform = [this](size_t index, const Vector3& position, const Vector3& rotation) {
			if (index >= enemySpawns_.size()) return;
			enemySpawns_[index].position = position;
			enemySpawns_[index].rotation = rotation;
			for (const auto& enemy : enemies_) {
				if (enemy && enemy->GetSpawnPointIndex() == index) {
					enemy->SetPosition(position);
					enemy->SetRotation(rotation);
					break;
				}
			}
		};
		panels.placement.updateObstacleCollision = [this](size_t index, bool enabled, bool mesh, const Vector3& offset, const Vector3& scale) {
			if (index >= obstacles_.size()) return;
			auto it = obstacles_.begin();
			std::advance(it, index);
			(*it)->SetCollisionEnabled(enabled);
			(*it)->SetUseMeshCollider(mesh);
			(*it)->SetCollisionOffset(offset);
			(*it)->SetCollisionScale(scale);
		};
		panels.placement.simulationManager = simulationManager_.get();
		panels.placement.setDebugCameraActive = [this](bool active) { SetDebugCameraActive(active); };
		panels.camera = { isDebugCameraActive_, debugFlyCamera_.get(), camera.get(),
			IsCinematicLockOnCameraEnabled(), targetSelection_.HasLockedEnemy(),
			panels.placement.setDebugCameraActive, [this] { ResetDebugCameraToPlayer(); },
			[this](bool enabled) { SetCinematicLockOnCameraEnabled(enabled); } };
		panels.balance = { &gameplayBalanceSettings_, player_.get(), CollectGameplayBalanceMissileSettings(),
			[this](const GameplayBalanceMissileSettings& settings) { ApplyGameplayBalanceMissileSettings(settings); },
			[this] { ApplyGameplayBalanceSettings(); }, [this] { return SaveGameplayBalanceSettings(); },
			[this] { return LoadGameplayBalanceSettings(); }, [this] { uiManager_->DrawAmmoSettingsUI(ammoManager_.get()); },
			[this] { simulationManager_->StartSpecialAttackTest(); } };
		panels.simulation = simulationManager_.get();
		panels.explosions = explosionManager_.get();
		panels.ammo = ammoManager_.get();
		panels.boundarySettings = &boundaryShieldSettings_;
		panels.tutorialRequirements = &tutorialRequirements_;
		uiManager_->UpdateUI(panels);
	}
#endif
	sprite->Update();
}

void GamePlayScene::Draw() {
	CG2::Engine::Camera* renderCamera = isDebugCameraActive_ ? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get();
	if (!renderCamera) {
		return;
	}
	GameplayWorldRenderer::Draw({
		renderCamera, isEditorPreviewPlaying_,
		warpExitPresentation_.IsActive() || introBoostState_.IsActive(),
		showPlane, showModel, showBones, showDebugColliders,
		tutorialController_.IsEnabled(), tutorialController_.GetPhaseFrames(),
		songState_.IsActive(), songState_.GetFrame(),
		environmentRenderer_.get(), player_.get(), missileManager_.get(), enemyBulletManager_.get(),
		&enemies_, &enemyDefeatEffectController_, &obstacles_, &objects, myModelObject.get(),
		&tutorialGoalMarker_, &boundaryShieldRenderer_, &boundaryShieldSettings_.Get(),
		skeletonLinesObject.get(), &debugColliderRenderer_, &warpExitPresentation_,
		&songFlightTrailRenderer_, explosionManager_.get(),
		!IsDebugTestArenaMode() || debugTestShowStage_,
		!IsDebugTestArenaMode() || debugTestShowPlayer_,
		!IsDebugTestArenaMode() || debugTestShowBoss_,
		!IsDebugTestArenaMode() || debugTestShowProjectiles_,
		!IsDebugTestArenaMode() || debugTestShowParticles_,
	});

	CG2::Engine::SpriteCommon::GetInstance()->SetCommonPipelineState();
	if (showSprite) {
		sprite->Draw();
	}
	if (!IsDebugTestArenaMode() || debugTestShowHud_) {
		DrawOverlay();
	}
}

void GamePlayScene::UpdateTutorial() {
	const bool isBlocked = bossClearSequence_.IsActive() ||
		IsTitleBackgroundMode() || IsAttractDemoMode() || pauseMenuState_.IsPaused() ||
		gameOverSequence_.IsActive() || warpExitPresentation_.IsActive() || introBoostState_.IsActive();
	if (sessionFlowController_.UpdateTutorial({
			isBlocked, defeatedEnemyCount_, gameplayElapsedFrames_,
			player_.get(), &obstacles_, &targetSelection_, &tutorialController_, &tutorialProgress_,
			&tutorialRequirements_.Get(), &tutorialGoalMarker_,
			&songState_, &specialAttackState_,
			enemies_.empty(), [this]() { BeginTutorialCombat(); },
			[this]() { SpawnTutorialSongTargets(); },
			[this]() { SpawnTutorialSpecialAttackTargets(); },
		})) {
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("CLEAR");
	}
}

void GamePlayScene::DrawOverlay() {
	if (isDebugCameraActive_ && !debugFlyCamera_) return;
	if (!isDebugCameraActive_ && !camera) return;

	CG2::Engine::Camera* activeCamera = isDebugCameraActive_ ? static_cast<CG2::Engine::Camera*>(debugFlyCamera_.get()) : camera.get();
	if (!activeCamera) return;

	overlayCoordinator_.Draw({
		activeCamera, IsTitleBackgroundMode(), IsAttractDemoMode(),
		IsDebugTestArenaMode() && debugTestShowHud_,
		warpFadeInAlpha_, gameplayBalanceSettings_.Get().songDurationFrames, gameplayElapsedFrames_,
		player_.get(), &enemies_, ammoManager_.get(), missileManager_.get(), lockOnManager_.get(),
		&warpExitPresentation_, &introBoostState_, &returnToTitleTransition_,
		&bossClearSequence_, &bossEncounterState_, &songState_, &specialAttackState_,
		&combatAlertState_, &targetSelection_, &multiLockChargeState_,
		&tutorialController_, &tutorialProgress_, &tutorialRequirements_.Get(), &tutorialGoalMarker_,
		&pauseMenuState_, &gameOverSequence_, &attractDemoController_.GetState(),
		&playerWeaponController_.GetSpecialMultiLockTargets(),
	});
}

void GamePlayScene::StartReturnToTitleTransition() {
	sessionFlowController_.StartReturnToTitleTransition(returnToTitleTransition_, audioController_);
}

void GamePlayScene::UpdateReturnToTitleTransition() {
	if (sessionFlowController_.UpdateReturnToTitleTransition(returnToTitleTransition_)) {
		CG2::Engine::SceneManager::GetInstance()->ChangeScene("TITLE");
	}
}

void GamePlayScene::ProcessDefeatedEnemies() {
	auto& enemies = enemies_;
	for (auto it = enemies.begin(); it != enemies.end(); ) {
		if (!(*it)->IsDead()) {
			++it;
			continue;
		}

		const bool defeatedBoss = (*it)->IsBoss();
		if (defeatedBoss && !IsAutoFlightMode() && !gameOverSequence_.IsActive()) {
			if (
				bossClearSequence_.TryBegin(it->get(), player_.get(), [this](Enemy* enemy) { ClearEnemyReferences(enemy); })) {
				++defeatedEnemyCount_;
			}
			++it;
			continue;
		}
		if (IsAutoFlightMode()) {
			// タイトル背景でも撃破された敵は残さない。倒した後は画面外から再出現させる。
			ClearEnemyReferences(it->get());
			it = enemies.erase(it);
			titleBackgroundEnemyState_.SetRespawnDelay(45); // 撃破後、約0.75秒後に次の敵を画面外から出現
			continue;
		}
		ClearEnemyReferences(it->get());
		enemyDefeatProcessor_.ProcessStandardDefeat(
			*(*it),
			enemySpawns_,
			enemyEventManager_,
			enemySpawnManager_,
			enemies,
			songState_);
		++defeatedEnemyCount_;
		it = enemies.erase(it);
	}
}

bool GamePlayScene::UpdateWaveAndBossProgression(const Vector3& targetBossPos, const Boss::Tuning* bossTuning) {
	auto& enemySpawns = enemySpawns_;
	auto& enemies = enemies_;
	auto& obstacles = obstacles_;

	enemySpawnManager_.Update(enemySpawns, enemies, obstacles);

	bool hasAnyEnemySpawned = false;
	for (const auto& spawn : enemySpawns) {
		if (!spawn.isBoss && spawn.hasSpawned) {
			hasAnyEnemySpawned = true;
			break;
		}
	}

	if (!IsAutoFlightMode() && !gameOverSequence_.IsActive() &&
		hasAnyEnemySpawned && enemies.empty() && !enemySpawnManager_.HasPendingSpawns()) {
		if (!bossEncounterState_.IsBossSpawned()) {
			OutputDebugStringA("[GamePlayScene] All enemies defeated! Spawning Boss...\n");
			bossSpawnController_.Spawn(targetBossPos, bossTuning, obstacles, enemies);
			// 警告を挟んでから戦闘へ入る。表示中は入力・敵AI・弾更新を止めているため、プレイヤーは安全に認識できる。
			bossEncounterState_.BeginIntro();
		} else {
			OutputDebugStringA("[GamePlayScene] Boss defeated! Changing scene to CLEAR.\n");
			return true;
		}
	}

	return false;
}

bool GamePlayScene::UpdateEnemyAndWavePhase(bool updateSelectedEnemies, CG2::Engine::ParticleManager* particleManager) {
	if (!updateSelectedEnemies) {
		for (auto& enemy : enemies_) {
			enemy->UpdateModel();
		}
		return false;
	}

	Vector3 playerPos = player_.get() ? player_->GetOBB().center : Vector3{ 0.0f, 0.0f, 0.0f };
	EnemyDefeatEffectController* defeatEffects = &enemyDefeatEffectController_;
	enemyUpdateCoordinator_.UpdateEnemies({
		IsAutoFlightMode(),
		gameplayBalanceSettings_.Get().bossMaxActiveMinions,
		player_.get(),
		&enemies_,
		&obstacles_,
		enemyBulletManager_.get(),
		explosionManager_.get(),
		particleManager,
		&combatAlertState_,
		[defeatEffects, particleManager](GroundEnemy& enemy) {
			if (defeatEffects) defeatEffects->SpawnNormalEnemyDebris(enemy, particleManager);
		},
		[defeatEffects](GroundEnemy& enemy) {
			if (defeatEffects) defeatEffects->SpawnHomingEnemyImplosion(enemy);
		},
		[this](Boss& boss) {
			bossMinionSpawner_.SpawnRequestedMinions(boss, gameplayBalanceSettings_.Get().bossMaxActiveMinions, enemies_);
			return CG2::Engine::ObjectView<Enemy>(enemies_);
		},
	}, playerPos);
	ProcessDefeatedEnemies();

	if (IsAutoFlightMode() && player_) {
		if (!targetSelection_.HasAliveLockedEnemy()) {
			targetSelection_.SetLockedTarget(
				titleBackgroundEnemyController_.AcquireTarget(
					*player_, enemies_, titleBackgroundEnemyState_), -1);
		}
		if (Enemy* lockedEnemy = FindOwnedEnemy(targetSelection_.GetLockedEnemy())) {
			if (camera) {
				titleBackgroundEnemyFlightController_.Update(
					*player_, *lockedEnemy, *camera,
					obstacles_, titleBackgroundEnemyState_, gameplayModeController_.GetTitleBackgroundFrame());
			}
			titleBackgroundEnemyWeaponController_.Update(
				*lockedEnemy, titleBackgroundEnemyState_, missilePresetManager_.get());
		}
	}

	if (!IsDebugTestArenaMode()) {
		Vector3 targetBossPos = playerPos;
		const Boss::Tuning* bossTuning = nullptr;
		if (uiManager_.get()) {
			targetBossPos = uiManager_->GetBossBattlePosition();
			bossTuning = &uiManager_->GetBossTuning();
		}
		if (UpdateWaveAndBossProgression(targetBossPos, bossTuning)) {
			return true;
		}
	}

	for (auto& obstacle : obstacles_) {
		obstacle->Update();
	}
	return false;
}

void GamePlayScene::BeginTutorialCombat() {
	if (tutorialController_.HasCombatTargets() ||
		!player_.get()) {
		return;
	}

	// 本編のスポーン情報をチュートリアルへ持ち込まない。ここで生成する最初の3機だけが
	// 攻撃フェーズの対象になり、プレイヤーを追尾・攻撃しない。
	ClearCombatants();

	const Vector3 playerPosition = player_->GetPosition();
	const Vector3 forward = NormalizeOrVector3(player_->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
	const Vector3 right = NormalizeOrVector3({ forward.z, 0.0f, -forward.x }, { 1.0f, 0.0f, 0.0f });
	const std::array<Vector3, 3> targetOffsets = {
		AddVector3(ScaleVector3(forward, 22.0f), { 0.0f, 1.5f, 0.0f }),
		AddVector3(AddVector3(ScaleVector3(forward, 27.0f), ScaleVector3(right, -7.0f)), { 0.0f, 4.5f, 0.0f }),
		AddVector3(AddVector3(ScaleVector3(forward, 31.0f), ScaleVector3(right, 7.0f)), { 0.0f, -1.5f, 0.0f }),
	};

	for (const Vector3& offset : targetOffsets) {
		auto target = std::make_unique<Enemy>();
		target->Initialize(AddVector3(playerPosition, offset));
		target->SetTrainingTarget(true);
		enemies_.push_back(std::move(target));
	}
	tutorialController_.MarkCombatTargetsSpawned();
}

void GamePlayScene::SpawnTutorialSongTargets() {
	if (!player_) {
		return;
	}

	const Vector3 playerPosition = player_->GetPosition();
	const Vector3 forward = NormalizeOrVector3(player_->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
	const Vector3 right = NormalizeOrVector3({ forward.z, 0.0f, -forward.x }, { 1.0f, 0.0f, 0.0f });
	const std::array<Vector3, 3> targetOffsets = {
		AddVector3(AddVector3(ScaleVector3(forward, 28.0f), ScaleVector3(right, -10.0f)), { 0.0f, 2.0f, 0.0f }),
		AddVector3(ScaleVector3(forward, 34.0f), { 0.0f, 6.0f, 0.0f }),
		AddVector3(AddVector3(ScaleVector3(forward, 38.0f), ScaleVector3(right, 11.0f)), { 0.0f, -2.0f, 0.0f }),
	};
	for (const Vector3& offset : targetOffsets) {
		auto target = std::make_unique<Enemy>();
		target->Initialize(AddVector3(playerPosition, offset));
		target->SetTrainingTarget(true);
		enemies_.push_back(std::move(target));
	}
}

void GamePlayScene::SpawnTutorialSpecialAttackTargets() {
	if (!player_) {
		return;
	}

	const Vector3 playerPosition = player_->GetPosition();
	const Vector3 forward = NormalizeOrVector3(player_->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
	const Vector3 right = NormalizeOrVector3({ forward.z, 0.0f, -forward.x }, { 1.0f, 0.0f, 0.0f });
	const std::array<Vector3, 4> targetOffsets = {
		AddVector3(AddVector3(ScaleVector3(forward, 30.0f), ScaleVector3(right, -14.0f)), { 0.0f, 3.0f, 0.0f }),
		AddVector3(ScaleVector3(forward, 35.0f), { 0.0f, 7.0f, 0.0f }),
		AddVector3(ScaleVector3(forward, 39.0f), { 0.0f, -3.0f, 0.0f }),
		AddVector3(AddVector3(ScaleVector3(forward, 44.0f), ScaleVector3(right, 14.0f)), { 0.0f, 1.0f, 0.0f }),
	};
	for (const Vector3& offset : targetOffsets) {
		auto target = std::make_unique<Enemy>();
		target->Initialize(AddVector3(playerPosition, offset));
		target->SetTrainingTarget(true);
		enemies_.push_back(std::move(target));
	}
}

void GamePlayScene::ClearCombatants() {
	ClearAllEnemyReferences();
	enemies_.clear();
	enemySpawns_.clear();
	enemySpawnManager_.Clear();
	bossEncounterState_.Reset();
}

void GamePlayScene::ResetWarpSessionProgress() {
	defeatedEnemyCount_ = 0;
	gameplayElapsedFrames_ = 0;
	SetEditorPreviewPlaying(true);
	warpFadeInAlpha_ = 1.0f;
}

void GamePlayScene::AdvanceGameplayClock() {
	if (gameplayElapsedFrames_ < (std::numeric_limits<int>::max)()) ++gameplayElapsedFrames_;
}

void GamePlayScene::UpdateDebugAnimationPose(bool advance) {
	if (animationData.duration <= 0.0f) return;
	if (advance) animationTime = std::fmod(animationTime + 1.0f / 60.0f, animationData.duration);
	CG2::Engine::ApplyAnimation(skeleton, animationData, animationTime);
	CG2::Engine::Update(skeleton);
	if (enableSkinning && myModelObject) myModelObject->UpdateSkinCluster(skeleton);
}

Enemy* GamePlayScene::FindOwnedEnemy(const Enemy* identity) {
	for (const auto& enemy : enemies_) if (enemy.get() == identity) return enemy.get();
	return nullptr;
}

void GamePlayScene::NotifyEnemyLocked(const Enemy* identity) {
	if (Enemy* enemy = FindOwnedEnemy(identity)) enemy->StartChasingPlayer();
}

void GamePlayScene::PrepareStageObstacles() {
	for (const auto& obstacle : obstacles_) {
		if (!obstacle) continue;
		obstacle->SetCollisionEnabled(true);
		obstacle->Update();
	}
}
