#include "TutorialPhaseController.h"

#include "TutorialProgressTracker.h"
#include "TutorialRequirementsManager.h"

void TutorialPhaseController::Reset(bool enabled) {
	enabled_ = enabled;
	state_ = CreateTutorialState(enabled ? TutorialPhase::Flight : TutorialPhase::Disabled);
	phaseFrames_ = 0;
	transitionFeedbackFrames_ = 0;
	pendingPhase_ = TutorialPhase::Disabled;
	pendingResult_ = {};
	combatTargetsSpawned_ = false;
}

void TutorialPhaseController::TransitionTo(TutorialPhase next) {
	state_ = CreateTutorialState(next);
	phaseFrames_ = 0;
}

TutorialPhaseResult TutorialPhaseController::Update(const TutorialPhaseInput& input,
	const TutorialRequirements& requirements, TutorialProgressTracker& progress) {
	TutorialPhaseResult result;
	if (!enabled_ || !state_ || state_->GetPhase() == TutorialPhase::Disabled) {
		return result;
	}
	if (input.skipRequested) {
		TransitionTo(TutorialPhase::Disabled);
		transitionFeedbackFrames_ = 0;
		result.clearGoal = true;
		return result;
	}

	++phaseFrames_;
	if (transitionFeedbackFrames_ > 0) {
		if (--transitionFeedbackFrames_ == 0) {
			const TutorialPhaseResult completedResult = pendingResult_;
			TransitionTo(pendingPhase_);
			pendingResult_ = {};
			return completedResult;
		}
		return result;
	}

	TutorialPhaseInput stateInput = input;
	stateInput.combatTargetsDefeated = combatTargetsSpawned_ && input.combatTargetsDefeated;
	const TutorialPhase next = state_->Update(stateInput, requirements, progress, result);
	if (next != state_->GetPhase()) {
		// SEを使わず、短い視覚フィードバックだけで達成を知らせてから次の課題へ進む。
		constexpr int kTransitionFeedbackFrames = 42;
		transitionFeedbackFrames_ = kTransitionFeedbackFrames;
		pendingPhase_ = next;
		pendingResult_ = result;
		return {};
	}
	return result;
}
