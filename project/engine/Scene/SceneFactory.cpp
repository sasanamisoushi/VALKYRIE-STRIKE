#include "SceneFactory.h"
#include "SceneManager.h"
#include "Game/Scene/TitleScene.h"
#include "Game/Scene/GamePlayScene.h"
#include "Game/Scene/GameOverScene.h"
#include "Game/Scene/ClearScene.h"
#include "Game/Scene/LoadingScene.h"
#include <cassert>

std::unique_ptr<BaseScene> SceneFactory::CreateScene(const std::string &sceneName) {
	std::unique_ptr<BaseScene> newScene = nullptr;

	// 文字列に応じて、生成するシーンを変える
	if (sceneName == "TITLE") {
		newScene = std::make_unique<TitleScene>();
	} else if (sceneName == "LOADING") {
		newScene = std::make_unique<LoadingScene>();
	} else if (sceneName == "GAMEPLAY") {
		newScene = std::make_unique<GamePlayScene>();
	} else if (sceneName == "CODEX_DEMO") {
		newScene = std::make_unique<GamePlayScene>(GamePlayScene::Mode::CodexDemo);
	} else if (sceneName == "ATTRACT_DEMO") {
		newScene = std::make_unique<GamePlayScene>(GamePlayScene::Mode::AttractDemo);
	} else if (sceneName == "SHIELD_TEST_ARENA") {
		newScene = std::make_unique<GamePlayScene>(GamePlayScene::Mode::DebugTestArena);
	} else if (sceneName == "GAMEOVER") {
		newScene = std::make_unique<GameOverScene>(SceneManager::GetInstance()->GetMissionResult());
	} else if (sceneName == "CLEAR") {
		newScene = std::make_unique<ClearScene>(SceneManager::GetInstance()->GetMissionResult());
	}

	// 該当するシーン名がない場合はエラーで止める
	assert(newScene != nullptr && "Unknown scene name!");

	return newScene;
}


