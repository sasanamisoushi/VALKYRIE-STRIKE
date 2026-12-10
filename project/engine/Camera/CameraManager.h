#pragma once
#include <vector>
#include <memory>
#include "Camera.h"

namespace CG2::Engine {

class CameraManager {
public:

	//初期化
	void Initialize();

	//更新 (アクティブなカメラのみ)
	void Update();

	//カメラ登録
	void AddCamera(std::unique_ptr<CG2::Engine::Camera> camera);

	//アクティブカメラ切り替え
	void SetActiveCamera(size_t index);

	//getter
	CG2::Engine::Camera *GetActiveCamera() const {
		if (activeIndex_ >= cameras_.size()) return nullptr;
		return cameras_[activeIndex_].get();
	}
	const Matrix4x4 &GetViewMatrix() const {
		const CG2::Engine::Camera *camera = GetActiveCamera();
		return camera ? camera->GetViewMatrix() : IdentityMatrix();
	}
	const Matrix4x4 &GetProjectionMatrix() const {
		const CG2::Engine::Camera *camera = GetActiveCamera();
		return camera ? camera->GetProjectionMatrix() : IdentityMatrix();
	}
	const Matrix4x4 &GetViewProjectionMatrix() const {
		const CG2::Engine::Camera *camera = GetActiveCamera();
		return camera ? camera->GetViewProjectionMatrix() : IdentityMatrix();
	}

private:
	static const Matrix4x4 &IdentityMatrix() {
		static const Matrix4x4 kIdentity = MyMath::MakeIdentity4x4();
		return kIdentity;
	}

	std::vector<std::unique_ptr<CG2::Engine::Camera>> cameras_;

	size_t activeIndex_ = 0;

};

} // namespace CG2::Engine

