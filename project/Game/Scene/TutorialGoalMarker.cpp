#include "engine/Utility/ObjectView.h"
#include "TutorialGoalMarker.h"

#include "3D/Model.h"
#include "3D/Object3dCommon.h"
#include "Game/Player/Player.h"
#include "engine/math/MyMath.h"

#include <cmath>

void TutorialGoalMarker::Reset() {
	active_ = false;
	activeCheckpoint_ = TutorialCheckpoint::None;
	completedCheckpoints_.fill(false);
	ring_.reset();
}

void TutorialGoalMarker::Deactivate() {
	active_ = false;
	activeCheckpoint_ = TutorialCheckpoint::None;
}

bool TutorialGoalMarker::ActivateRing(const Vector3& position, const Vector4& color) {
	position_ = position;
	active_ = true;
	if (!ring_) {
		ring_ = std::make_unique<CG2::Engine::Primitive>();
		ring_->Initialize(CG2::Engine::Object3dCommon::GetInstance(), CG2::Engine::PrimitiveType::Ring);
	}
	if (CG2::Engine::Model* model = ring_->GetModel()) {
		model->SetColor(color);
		model->SetEnableLighting(false);
	}
	return true;
}

bool TutorialGoalMarker::Activate(Player* player, CG2::Engine::ObjectView<const Obstacle> obstacles) {
	if (active_ || !player) {
		return false;
	}

	Vector3 stageCenter{};
	for (const auto& obstacle : obstacles) {
		if (obstacle && obstacle->IsStageBounds()) {
			stageCenter = obstacle->GetPosition();
			break;
		}
	}
	activeCheckpoint_ = TutorialCheckpoint::None;
	return ActivateRing({ stageCenter.x, player->GetPosition().y, stageCenter.z }, { 0.12f, 0.90f, 1.0f, 1.0f });
}

bool TutorialGoalMarker::EnsureTrainingCheckpoint(TutorialCheckpoint checkpoint, const Vector3& position) {
	const size_t index = static_cast<size_t>(checkpoint);
	if (checkpoint == TutorialCheckpoint::None || checkpoint == TutorialCheckpoint::Count ||
		completedCheckpoints_[index]) {
		return false;
	}
	if (active_ && activeCheckpoint_ == checkpoint) {
		return true;
	}
	activeCheckpoint_ = checkpoint;
	return ActivateRing(position, { 0.45f, 1.0f, 0.60f, 1.0f });
}

bool TutorialGoalMarker::UpdateTrainingCheckpoint(const Player& player) {
	if (!active_ || activeCheckpoint_ == TutorialCheckpoint::None) {
		return false;
	}
	const Vector3 delta = {
		player.GetPosition().x - position_.x,
		player.GetPosition().y - position_.y,
		player.GetPosition().z - position_.z,
	};
	if (CG2::Engine::MyMath::Length(delta) > kCheckpointReachDistance) {
		return false;
	}
	completedCheckpoints_[static_cast<size_t>(activeCheckpoint_)] = true;
	Deactivate();
	return true;
}

bool TutorialGoalMarker::IsTrainingCheckpointComplete(TutorialCheckpoint checkpoint) const {
	const size_t index = static_cast<size_t>(checkpoint);
	return checkpoint != TutorialCheckpoint::None && checkpoint != TutorialCheckpoint::Count &&
		completedCheckpoints_[index];
}

void TutorialGoalMarker::Draw(int phaseFrames) {
	if (!active_ || !ring_) {
		return;
	}
	const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(phaseFrames) * 0.12f);
	ring_->SetTranslate(position_);
	ring_->SetRotate({ 0.0f, 0.0f, static_cast<float>(phaseFrames) * 0.018f });
	const float ringScale = 4.6f + pulse * 0.9f;
	ring_->SetScale({ ringScale, ringScale, 1.0f });
	ring_->Update();
	CG2::Engine::Object3dCommon::GetInstance()->SetEffectDrawSettings();
	ring_->Draw();
	CG2::Engine::Object3dCommon::GetInstance()->SetCommonDrawSettings();
}
