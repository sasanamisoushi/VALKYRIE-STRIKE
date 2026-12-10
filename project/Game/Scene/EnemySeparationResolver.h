#pragma once
#include "engine/Utility/ObjectView.h"

#include <list>
#include <memory>

class Enemy;

// 生存中の通常敵が重ならないよう、水平方向の位置補正を行う。
class EnemySeparationResolver {
public:
	void Resolve(CG2::Engine::ObjectView<Enemy> enemies) const;
};
