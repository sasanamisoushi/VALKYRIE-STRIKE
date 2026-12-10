#include "SceneFactory.h"
#include "engine/Scene/SceneManager.h"
#include "Game/Scene/TitleScene.h"
#include "Game/Scene/GamePlayScene.h"
#include "Game/Scene/GameOverScene.h"
#include "Game/Scene/ClearScene.h"
#include "Game/Scene/LoadingScene.h"
#include <array>
#include <cassert>

namespace {
struct SceneCreatorEntry {
	const char* name;
	std::unique_ptr<BaseScene>(*create)();
};

constexpr std::array<SceneCreatorEntry, 8> kSceneCreators = {{
	{ "TITLE", []() -> std::unique_ptr<BaseScene> { return std::make_unique<TitleScene>(); } },
	{ "LOADING", []() -> std::unique_ptr<BaseScene> { return std::make_unique<LoadingScene>(); } },
	{ "GAMEPLAY", []() -> std::unique_ptr<BaseScene> { return std::make_unique<GamePlayScene>(); } },
	{ "CODEX_DEMO", []() -> std::unique_ptr<BaseScene> { return std::make_unique<GamePlayScene>(GamePlayScene::Mode::CodexDemo); } },
	{ "ATTRACT_DEMO", []() -> std::unique_ptr<BaseScene> { return std::make_unique<GamePlayScene>(GamePlayScene::Mode::AttractDemo); } },
	{ "SHIELD_TEST_ARENA", []() -> std::unique_ptr<BaseScene> { return std::make_unique<GamePlayScene>(GamePlayScene::Mode::DebugTestArena); } },
	{ "GAMEOVER", []() -> std::unique_ptr<BaseScene> { return std::make_unique<GameOverScene>(CG2::Engine::SceneManager::GetInstance()->GetMissionResult()); } },
	{ "CLEAR", []() -> std::unique_ptr<BaseScene> { return std::make_unique<ClearScene>(CG2::Engine::SceneManager::GetInstance()->GetMissionResult()); } },
}};
} // namespace

std::unique_ptr<BaseScene> SceneFactory::CreateScene(const std::string &sceneName) {
	for (const SceneCreatorEntry &entry : kSceneCreators) {
		if (sceneName == entry.name) {
			return entry.create();
		}
	}

	// 該当するシーン名がない場合はエラーで止める
	assert(false && "Unknown scene name!");
	return nullptr;
}
