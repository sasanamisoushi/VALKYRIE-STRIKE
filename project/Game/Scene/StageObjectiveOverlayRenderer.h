#pragma once
#include "engine/Utility/ObjectView.h"

#include <list>
#include <memory>

class Enemy;
class Player;

// ステージ目標と残り敵数を表示する HUD オーバーレイを描画する。
class StageObjectiveOverlayRenderer {
public:
	void Draw(bool enabled, const Player* player,
		CG2::Engine::ObjectView<const Enemy> enemies, bool isBossObjective,
		float screenWidth, float screenHeight) const;
};
