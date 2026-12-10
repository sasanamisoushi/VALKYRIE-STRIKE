#include "engine/Graphics/D3DResourceLeakChecker.h"
#include "Game/base/Game.h"

#pragma comment(lib,"Dbghelp.lib")

//Windowsアプリでのエントリーポイント(main関数)
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
	CG2::Engine::D3DResourceLeakChecker leakCheck;

	// ゲーム本体の生成
	std::unique_ptr<Game> game = std::make_unique<Game>();

	//初期化
	game->Run();

	return 0;
}

