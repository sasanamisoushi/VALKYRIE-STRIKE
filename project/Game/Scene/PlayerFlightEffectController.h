#pragma once
#include "engine/Utility/ObjectView.h"

#include <list>
#include <memory>

namespace CG2::Engine { class Camera; }
class DamageFeedbackState;
namespace CG2::Engine { class ParticleManager; }
class Player;
class SongFlightTrailRenderer;
class SongState;
class WarpExitPresentationState;
class Obstacle;
struct GameplayBalanceSettings;

// プレイヤー移動後の飛行・視覚エフェクト更新に必要な文脈。
struct PlayerFlightEffectContext {
	bool shouldUpdateGame = false;
	bool isGameOverActive = false;
	bool isTitleBackgroundMode = false;
	int gameplayElapsedFrames = 0;
	const GameplayBalanceSettings* balanceSettings = nullptr;
	const Player* player = nullptr;
	CG2::Engine::Camera* activeCamera = nullptr;
	CG2::Engine::ParticleManager* particleManager = nullptr;
	const SongState* songState = nullptr;
	SongFlightTrailRenderer* songFlightTrailRenderer = nullptr;
	WarpExitPresentationState* warpExitPresentation = nullptr;
	CG2::Engine::ObjectView<const Obstacle> obstacles = nullptr;
};

// 低空高速飛行時のスピードライン、歌発動中の飛行トレイル更新、
// 加速ビネット／被弾ポストエフェクトなど、プレイヤー周辺の視覚演出を統括する。
class PlayerFlightEffectController {
public:
	void UpdatePostEffect(const Player* player, DamageFeedbackState& damageFeedbackState) const;
	void UpdateAfterPlayerMovement(const PlayerFlightEffectContext& context);

private:
	void EmitLowAltitudeSpeedRush(const PlayerFlightEffectContext& context);
	void EmitLowAltitudeDownwash(const PlayerFlightEffectContext& context) const;
	float speedRushBoostBlend_ = 0.0f;
	float speedRushEmissionRemainder_ = 0.0f;
	float speedRushSurgeRemaining_ = 0.0f;
	bool wasSpeedRushBoosting_ = false;
	int lastSpeedRushFrame_ = -1;
};
