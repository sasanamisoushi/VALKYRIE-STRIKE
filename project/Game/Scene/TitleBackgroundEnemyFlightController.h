#pragma once
#include "engine/Utility/ObjectView.h"

#include <list>
#include <memory>

namespace CG2::Engine { class Camera; }
class Enemy;
class Obstacle;
class Player;
class TitleBackgroundEnemyState;

// タイトル背景用の敵機について、巡航軌道、画面内への補正、進入演出を更新する。
class TitleBackgroundEnemyFlightController {
public:
	void Update(Player& player, Enemy& enemy, CG2::Engine::Camera& camera,
		CG2::Engine::ObjectView<const Obstacle> obstacles,
		TitleBackgroundEnemyState& state, int titleBackgroundFrame) const;
};
