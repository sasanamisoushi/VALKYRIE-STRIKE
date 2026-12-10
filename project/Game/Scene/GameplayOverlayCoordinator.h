#pragma once
#include "engine/Utility/ObjectView.h"

#include "2D/Sprite.h"
#include "AttractDemoOverlayRenderer.h"
#include "BossClearOverlayRenderer.h"
#include "BossIntroOverlayRenderer.h"
#include "CombatHudOverlayRenderer.h"
#include "CombatHudSpriteRenderer.h"
#include "GameOverOverlayRenderer.h"
#include "MissionStartOverlayRenderer.h"
#include "MultiLockTarget.h"
#include "PauseMenuOverlayRenderer.h"
#include "RadarRenderer.h"
#include "ReticleOverlayRenderer.h"
#include "ReturnToTitleOverlayRenderer.h"
#include "StageObjectiveOverlayRenderer.h"
#include "TutorialOverlayRenderer.h"

#include <list>
#include <memory>
#include <vector>

class AmmoManager;
class AttractDemoState;
class BossClearSequenceController;
class BossEncounterState;
namespace CG2::Engine { class Camera; }
class CombatAlertState;
class Enemy;
class GameOverSequence;
class IntroBoostState;
class LockOnManager;
class MissileManager;
class MultiLockChargeState;
class PauseMenuState;
class Player;
class ReturnToTitleTransition;
class SongState;
class SpecialAttackState;
class TargetSelectionState;
class TutorialGoalMarker;
class TutorialPhaseController;
class TutorialProgressTracker;
class WarpExitPresentationState;
struct TutorialRequirements;

struct GameplayOverlayDrawContext {
	CG2::Engine::Camera* activeCamera = nullptr;
	bool isTitleBackgroundMode = false;
	bool isAttractDemoMode = false;
	bool showDebugTargetCircle = false;
	float warpFadeInAlpha = 0.0f;
	int songDurationFrames = 0;
	int gameplayElapsedFrames = 0;
	Player* player = nullptr;
	CG2::Engine::ObjectView<const Enemy> enemies = nullptr;
	const AmmoManager* ammoManager = nullptr;
	const MissileManager* missileManager = nullptr;
	LockOnManager* lockOnManager = nullptr;
	const WarpExitPresentationState* warpExitPresentation = nullptr;
	const IntroBoostState* introBoostState = nullptr;
	const ReturnToTitleTransition* returnToTitleTransition = nullptr;
	const BossClearSequenceController* bossClearSequence = nullptr;
	const BossEncounterState* bossEncounterState = nullptr;
	const SongState* songState = nullptr;
	const SpecialAttackState* specialAttackState = nullptr;
	const CombatAlertState* combatAlertState = nullptr;
	const TargetSelectionState* targetSelection = nullptr;
	const MultiLockChargeState* multiLockChargeState = nullptr;
	const TutorialPhaseController* tutorialController = nullptr;
	const TutorialProgressTracker* tutorialProgress = nullptr;
	const TutorialRequirements* tutorialRequirements = nullptr;
	const TutorialGoalMarker* tutorialGoalMarker = nullptr;
	const PauseMenuState* pauseMenuState = nullptr;
	const GameOverSequence* gameOverSequence = nullptr;
	const AttractDemoState* attractDemoState = nullptr;
	const std::vector<MultiLockTarget>* specialMultiLockTargets = nullptr;
};

// 戦闘 HUD、レティクル、レーダー、各種演出・ポーズオーバーレイの初期化と描画順を統括する。
class GameplayOverlayCoordinator {
public:
	void Initialize();
	void Draw(const GameplayOverlayDrawContext& context);

private:
	void DrawPauseOverlay(const GameplayOverlayDrawContext& context, float screenWidth, float screenHeight);
	void DrawWarpFadeIn(float warpFadeInAlpha, float screenWidth, float screenHeight);

	std::unique_ptr<CG2::Engine::Sprite> warpFadeInSprite_;
	std::unique_ptr<CG2::Engine::Sprite> gameOverWhiteoutSprite_;
	std::unique_ptr<CG2::Engine::Sprite> bossCinematicTopBarSprite_;
	std::unique_ptr<CG2::Engine::Sprite> bossCinematicBottomBarSprite_;
	std::unique_ptr<CG2::Engine::Sprite> missionStartOverlaySprite_;
	std::unique_ptr<CG2::Engine::Sprite> missionClearOverlaySprite_;
	std::unique_ptr<CG2::Engine::Sprite> pauseOverlaySprite_;
	std::unique_ptr<CG2::Engine::Sprite> pausePanelSprite_;
	std::unique_ptr<CG2::Engine::Sprite> pauseMenuLabelsSprite_;

	MissionStartOverlayRenderer missionStartOverlayRenderer_;
	BossClearOverlayRenderer bossClearOverlayRenderer_;
	CombatHudSpriteRenderer combatHudSpriteRenderer_;
	CombatHudOverlayRenderer combatHudOverlayRenderer_;
	StageObjectiveOverlayRenderer stageObjectiveOverlayRenderer_;
	TutorialOverlayRenderer tutorialOverlayRenderer_;
	RadarRenderer radarRenderer_;
	ReticleOverlayRenderer reticleOverlayRenderer_;
	BossIntroOverlayRenderer bossIntroOverlayRenderer_;
	PauseMenuOverlayRenderer pauseMenuOverlayRenderer_;
	ReturnToTitleOverlayRenderer returnToTitleOverlayRenderer_;
	GameOverOverlayRenderer gameOverOverlayRenderer_;
	AttractDemoOverlayRenderer attractDemoOverlayRenderer_;
};
