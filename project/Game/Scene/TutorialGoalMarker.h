#pragma once
#include "engine/Utility/ObjectView.h"

#include "3D/Primitive.h"
#include "Game/obstacle/Obstacle.h"

#include <array>
#include <cstdint>
#include <list>
#include <memory>

class Player;

// チュートリアルで操作を誘発する通過リング。
enum class TutorialCheckpoint : uint8_t {
	None,
	FlightAcceleration,
	FlightAltitude,
	FlightTurn,
	GerwalkHover,
	GerwalkStrafe,
	Count,
};

// チュートリアルのチェックポイントと終了地点のリング表示を管理する。
class TutorialGoalMarker {
public:
	void Reset();
	void Deactivate();
	bool Activate(Player* player, CG2::Engine::ObjectView<const Obstacle> obstacles);
	bool EnsureTrainingCheckpoint(TutorialCheckpoint checkpoint, const Vector3& position);
	bool UpdateTrainingCheckpoint(const Player& player);
	bool IsTrainingCheckpointComplete(TutorialCheckpoint checkpoint) const;
	void Draw(int phaseFrames);

	bool IsActive() const { return active_; }
	bool IsTrainingCheckpointActive() const { return activeCheckpoint_ != TutorialCheckpoint::None; }
	const Vector3& GetPosition() const { return position_; }

private:
	bool ActivateRing(const Vector3& position, const Vector4& color);
	static constexpr float kCheckpointReachDistance = 4.5f;

	bool active_ = false;
	Vector3 position_{};
	TutorialCheckpoint activeCheckpoint_ = TutorialCheckpoint::None;
	std::array<bool, static_cast<size_t>(TutorialCheckpoint::Count)> completedCheckpoints_{};
	std::unique_ptr<CG2::Engine::Primitive> ring_;
};
