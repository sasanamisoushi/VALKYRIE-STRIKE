#include "CameraManager.h"
#include <cassert>

void CameraManager::Initialize() {
	activeIndex_ = 0;
}

void CameraManager::Update() {
	if (activeIndex_ >= cameras_.size() || !cameras_[activeIndex_]) {
		return;
	}
	cameras_[activeIndex_]->Update();
}


void CameraManager::AddCamera(std::shared_ptr<Camera> camera) {
	if (!camera) {
		return;
	}
	cameras_.push_back(std::move(camera));
}

void CameraManager::SetActiveCamera(size_t index) {
	if (index >= cameras_.size()) {
		assert(false && "CameraManager::SetActiveCamera: index out of range");
		return;
	}
	activeIndex_ = index;
}
