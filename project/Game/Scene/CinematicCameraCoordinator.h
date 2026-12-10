#pragma once
#include <functional>
struct Vector3;

class BossClearCameraState;
class BossClearFocusState;
class BossClearPhaseState;
class BossClearTimelineState;
namespace CG2::Engine { class Camera; }
class GameOverSequence;

// ゲームオーバー演出・ボス撃破演出のシネマティックカメラ更新を統括する。
class CinematicCameraCoordinator {
public:
	// いずれかの演出カメラを適用した場合は true を返す。
	bool TryUpdate(
		CG2::Engine::Camera* renderCamera,
		bool isDebugCameraActive,
		const GameOverSequence& gameOverSequence,
		const BossClearPhaseState& bossClearPhaseState,
		const BossClearTimelineState& bossClearTimeline,
		const BossClearFocusState& bossClearFocusState,
		const BossClearCameraState& bossClearCameraState,
	const std::function<void(const Vector3&)>& updateCameraAnchor,
		float phase1DurationSec,
		float phase2FlashDurationSec) const;

private:
	void UpdateGameOverCamera(CG2::Engine::Camera* renderCamera, const GameOverSequence& gameOverSequence) const;
	void UpdateBossClearCamera(
		CG2::Engine::Camera* renderCamera,
		const BossClearPhaseState& phaseState,
		const BossClearTimelineState& timeline,
		const BossClearFocusState& focusState,
		const BossClearCameraState& cameraState,
	const std::function<void(const Vector3&)>& updateCameraAnchor,
		float phase1DurationSec,
		float phase2FlashDurationSec) const;
};
