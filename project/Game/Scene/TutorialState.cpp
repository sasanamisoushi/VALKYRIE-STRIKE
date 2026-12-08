#include "TutorialState.h"

#include "TutorialProgressTracker.h"
#include "TutorialRequirementsManager.h"

namespace {
	class DisabledTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Disabled; }
		TutorialPhase Update(const TutorialPhaseInput&, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult&) const override {
			return TutorialPhase::Disabled;
		}
	};

	class FlightTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Flight; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult&) const override {
			const auto status = progress.RecordFlight(input.forwardTriggered, input.altitudeInput, input.turnTriggered, requirements);
			return status.forwardComplete && status.altitudeComplete && status.turnComplete &&
				input.flightAccelerationCheckpointReached && input.flightAltitudeCheckpointReached &&
				input.flightTurnCheckpointReached
				? TutorialPhase::Gerwalk : TutorialPhase::Flight;
		}
	};

	class GerwalkTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Gerwalk; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult& result) const override {
			const auto status = progress.RecordGerwalk(input.isGerwalk, input.gerwalkHoverTriggered,
				input.gerwalkStrafeTriggered, requirements);
			if (!input.isGerwalk || !status.hoverComplete || !status.strafeComplete ||
				!input.gerwalkHoverCheckpointReached || !input.gerwalkStrafeCheckpointReached) {
				return TutorialPhase::Gerwalk;
			}
			result.beginCombat = true;
			return TutorialPhase::LockOn;
		}
	};

	class LockOnTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::LockOn; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult&) const override {
			return progress.RecordLock(input.isLocked, requirements) ? TutorialPhase::NormalFire : TutorialPhase::LockOn;
		}
	};

	class NormalFireTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::NormalFire; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult&) const override {
			return input.isGerwalk && progress.GetNormalShotsFired() >= requirements.normalShots
				? TutorialPhase::MultiLock : TutorialPhase::NormalFire;
		}
	};

	class MultiLockTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::MultiLock; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult&) const override {
			return progress.RecordFighterTransform(input.isFighter, requirements) &&
				progress.GetHomingLaunches() >= requirements.homingLaunches
				? TutorialPhase::Song : TutorialPhase::MultiLock;
		}
	};

	class SongTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Song; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult& result) const override {
			if (!progress.RecordSongActivation(input.isSongActive, requirements)) {
				return TutorialPhase::Song;
			}
			result.beginSongTargets = true;
			return TutorialPhase::SongDuration;
		}
	};

	class SongDurationTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::SongDuration; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult& result) const override {
			if (input.isSongActive) {
				return TutorialPhase::SongDuration;
			}
			result.beginSpecialAttackTargets = true;
			return TutorialPhase::SpecialAttack;
		}
	};

	class SpecialAttackTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::SpecialAttack; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements& requirements,
			TutorialProgressTracker& progress, TutorialPhaseResult&) const override {
			return progress.RecordSpecialAttackActivation(input.isSpecialAttackActive, requirements)
				? TutorialPhase::SpecialAttackDuration : TutorialPhase::SpecialAttack;
		}
	};

	class SpecialAttackDurationTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::SpecialAttackDuration; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult& result) const override {
			if (input.isSpecialAttackActive) {
				return TutorialPhase::SpecialAttackDuration;
			}
			result.activateGoal = true;
			return TutorialPhase::Navigation;
		}
	};

	class CombatTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Combat; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult& result) const override {
			if (!input.combatTargetsDefeated) {
				return TutorialPhase::Combat;
			}
			result.activateGoal = true;
			return TutorialPhase::Navigation;
		}
	};

	class NavigationTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Navigation; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult& result) const override {
			if (!input.goalReached) {
				return TutorialPhase::Navigation;
			}
			result.clearGoal = true;
			result.clearMission = true;
			return TutorialPhase::Disabled;
		}
	};

	class CompleteTutorialState final : public TutorialState {
	public:
		TutorialPhase GetPhase() const override { return TutorialPhase::Complete; }
		TutorialPhase Update(const TutorialPhaseInput& input, const TutorialRequirements&, TutorialProgressTracker&,
			TutorialPhaseResult&) const override {
			return input.completeConfirmed ? TutorialPhase::Disabled : TutorialPhase::Complete;
		}
	};
}

std::unique_ptr<TutorialState> CreateTutorialState(TutorialPhase phase) {
	switch (phase) {
	case TutorialPhase::Flight: return std::make_unique<FlightTutorialState>();
	case TutorialPhase::Gerwalk: return std::make_unique<GerwalkTutorialState>();
	case TutorialPhase::LockOn: return std::make_unique<LockOnTutorialState>();
	case TutorialPhase::NormalFire: return std::make_unique<NormalFireTutorialState>();
	case TutorialPhase::MultiLock: return std::make_unique<MultiLockTutorialState>();
	case TutorialPhase::Song: return std::make_unique<SongTutorialState>();
	case TutorialPhase::SongDuration: return std::make_unique<SongDurationTutorialState>();
	case TutorialPhase::SpecialAttack: return std::make_unique<SpecialAttackTutorialState>();
	case TutorialPhase::SpecialAttackDuration: return std::make_unique<SpecialAttackDurationTutorialState>();
	case TutorialPhase::Combat: return std::make_unique<CombatTutorialState>();
	case TutorialPhase::Navigation: return std::make_unique<NavigationTutorialState>();
	case TutorialPhase::Complete: return std::make_unique<CompleteTutorialState>();
	case TutorialPhase::Disabled: return std::make_unique<DisabledTutorialState>();
	}
	return std::make_unique<DisabledTutorialState>();
}
