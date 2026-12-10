#pragma once
#include "engine/Utility/ObjectView.h"

#include "BossClearCameraState.h"
#include "BossClearCrashState.h"
#include "BossClearEffectState.h"
#include "BossClearFocusState.h"
#include "BossClearPhaseState.h"
#include "BossClearPlayerExitState.h"
#include "BossClearTimelineState.h"
#include "BossCrashSmokeTrailManager.h"

#include <functional>
#include <list>
#include <memory>

class Enemy;
namespace CG2::Engine { class ExplosionManager; }
class Obstacle;
namespace CG2::Engine { class ParticleManager; }
class Player;

// ボス撃破後の墜落・大爆発・破片飛散・MISSION CLEAR 演出の開始と進行を一括管理する。
class BossClearSequenceController {
public:
	static constexpr float kPhase1DurationSec = 3.0f;
	static constexpr float kPhase2FlashDurationSec = 0.5f;
	static constexpr float kPhase3PlayerEscapeSec = 1.25f;
	static constexpr float kDebrisAftermathDurationSec = 1.6f;
	static constexpr float kMissionClearDurationSec = 2.6f;

	void Initialize();
	void Reset();

	// 撃破されたボスを受け取り、演出を開始できた場合は true を返す。
	bool TryBegin(
		Enemy* defeatedEnemy,
		Player* player,
		const std::function<void(Enemy*)>& clearEnemyReferences);

	// 演出を 1 フレーム進める。全演出が完了し CLEAR シーンへ遷移すべきなら true を返す。
	bool Update(
		bool isPaused,
		std::list<std::unique_ptr<Enemy>>& enemies,
		CG2::Engine::ObjectView<const Obstacle> obstacles,
		Player* player,
		CG2::Engine::ExplosionManager* explosionManager,
		CG2::Engine::ParticleManager* particles,
		const std::function<void(Enemy*)>& clearEnemyReferences);

	bool IsActive() const { return phaseState_.IsActive(); }
	const BossClearPhaseState& GetPhaseState() const { return phaseState_; }
	const BossClearTimelineState& GetTimeline() const { return timeline_; }
	const BossClearEffectState& GetEffectState() const { return effectState_; }
	const BossClearFocusState& GetFocusState() const { return focusState_; }
	const BossClearCameraState& GetCameraState() const { return cameraState_; }
	void UpdateCameraAnchor(const Vector3& position) {
		if (phaseState_.Is(BossClearPhase::DefeatCinematic) || phaseState_.Is(BossClearPhase::FinalExplosion)) {
			cameraState_.SetAnchorPosition(position);
		}
	}

private:
	BossClearPhaseState phaseState_;
	BossClearFocusState focusState_;
	BossClearCrashState crashState_;
	BossClearTimelineState timeline_;
	BossClearEffectState effectState_;
	BossClearCameraState cameraState_;
	BossClearPlayerExitState playerExitState_;
	BossCrashSmokeTrailManager smokeTrailManager_;
};
