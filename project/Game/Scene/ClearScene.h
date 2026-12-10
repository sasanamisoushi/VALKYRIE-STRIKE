#pragma once
#include "engine/Camera/Camera.h"
#include "2D/Sprite.h"
#include "Game/base/BaseScene.h"
#include "Game/Scene/ResultData.h"
#include <memory>

class ClearScene : public BaseScene {
public:
	explicit ClearScene(const MissionResultData& result = {}) : missionResult_(result) {}
	void Initialize() override;
	void Finalize() override;
	void Update() override;
	void Draw() override;

private:
	MissionResultData missionResult_{};
	std::unique_ptr<CG2::Engine::Camera> camera_;
	std::unique_ptr<CG2::Engine::Sprite> resultBackgroundSprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultFlowingWorldPrimarySprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultFlowingWorldSecondarySprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultStaticAircraftSprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultCloudFlowNearSprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultCloudFlowFarSprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultHudRingTopRightSprite_;
	std::unique_ptr<CG2::Engine::Sprite> resultHudRingBottomLeftSprite_;
	std::unique_ptr<CG2::Engine::Sprite> transitionFadeSprite_;
	int resultAnimationFrame_ = 0;
	float transitionFadeAlpha_ = 1.0f;
	bool isReturningToTitle_ = false;
	bool isDemoResult_ = false;
	int returnToTitleFrame_ = 0;
	static constexpr int kShutdownDurationFrames = 38;
	static constexpr int kDemoResultDurationFrames = 300;
};


