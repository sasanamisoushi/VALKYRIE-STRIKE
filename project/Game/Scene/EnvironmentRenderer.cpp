#include "EnvironmentRenderer.h"
#include "engine/Graphics/DirectXCommon.h"
#include "3D/Object3dCommon.h"
#include "engine/math/MyMath.h"
#include <cmath>
#include "SimulationControlPanel.h"
#include <externals/imgui/imgui.h>

#ifdef ENABLE_IMGUI
void EnvironmentRenderer::DrawVisibilityControls(const SimulationControlPanel& panel, const DebugDisplayControlsContext& controls) {
	DebugDisplayControlsContext mergedControls = controls;
	mergedControls.showSkybox = showSkybox_;
	mergedControls.showParticles = showParticles_;
	mergedControls.showCylinder = showCylinder_;
	mergedControls.showPartialRing = showPartialRing_;
	mergedControls.showNormalRing = showNormalRing_;
	const auto applyScene = mergedControls.apply;
	mergedControls.apply = [this, applyScene](const DebugDisplayControlsContext& settings) {
		showSkybox_ = settings.showSkybox;
		showParticles_ = settings.showParticles;
		showCylinder_ = settings.showCylinder;
		showPartialRing_ = settings.showPartialRing;
		showNormalRing_ = settings.showNormalRing;
		if (applyScene) applyScene(settings);
	};
	panel.DrawDebugDisplayControls(mergedControls);
}

void EnvironmentRenderer::DrawGeometrySettings() {
	ImGui::Separator();
	ImGui::Text("シリンダー設定");
	ImGui::DragFloat3("シリンダー座標", cylinderPos_, 0.01f);
	ImGui::DragFloat3("シリンダースケール", cylinderScale_, 0.01f);
	ImGui::DragFloat2("UVスクロール速度", cylinderUVScrollSpeed_, 0.001f);
	ImGui::SliderFloat("アルファリファレンス", &cylinderAlphaReference_, 0.0f, 1.0f);

	bool cChanged = false;
	if (ImGui::SliderInt("Subdivision##Cyl", &cylinderSubdivision_, 3, 128)) cChanged = true;
	if (ImGui::SliderInt("Vertical Subdivision", &cylinderVerticalSubdivision_, 1, 32)) cChanged = true;
	if (ImGui::DragFloat("Top Radius X", &cylinderTopRadiusX_, 0.01f)) cChanged = true;
	if (ImGui::DragFloat("Top Radius Z", &cylinderTopRadiusZ_, 0.01f)) cChanged = true;
	if (ImGui::DragFloat("Bottom Radius X", &cylinderBottomRadiusX_, 0.01f)) cChanged = true;
	if (ImGui::DragFloat("Bottom Radius Z", &cylinderBottomRadiusZ_, 0.01f)) cChanged = true;
	if (ImGui::DragFloat("Height", &cylinderHeight_, 0.01f)) cChanged = true;
	if (ImGui::ColorEdit4("Top Color", cylinderTopColor_)) cChanged = true;
	if (ImGui::ColorEdit4("Bottom Color", cylinderBottomColor_)) cChanged = true;
	if (ImGui::SliderFloat("Start Angle##Cyl", &cylinderStartAngle_, 0.0f, 360.0f)) cChanged = true;
	if (ImGui::SliderFloat("End Angle##Cyl", &cylinderEndAngle_, 0.0f, 360.0f)) cChanged = true;
	if (ImGui::Checkbox("Flip UV", &cylinderIsUvFlipped_)) cChanged = true;

	if (myCylinder_ && cChanged) {
		CG2::Engine::Model *model = myCylinder_->GetModel();
		if (model) {
			model->InitializeCylinder(model->GetModelCommon(),
				cylinderSubdivision_, cylinderVerticalSubdivision_,
				cylinderTopRadiusX_, cylinderTopRadiusZ_,
				cylinderBottomRadiusX_, cylinderBottomRadiusZ_,
				cylinderHeight_,
				{ cylinderTopColor_[0], cylinderTopColor_[1], cylinderTopColor_[2], cylinderTopColor_[3] },
				{ cylinderBottomColor_[0], cylinderBottomColor_[1], cylinderBottomColor_[2], cylinderBottomColor_[3] },
				cylinderStartAngle_, cylinderEndAngle_,
				cylinderIsUvFlipped_);
		}
	}

	ImGui::Separator();
	ImGui::Text("Partial Ring Settings");

	bool pRingChanged = false;
	if (ImGui::SliderInt("Subdivision", &prSubdivision_, 3, 128)) pRingChanged = true;
	if (ImGui::SliderFloat("Outer Radius", &prOuterRadius_, 0.1f, 5.0f)) pRingChanged = true;
	if (ImGui::SliderFloat("Inner Radius", &prInnerRadius_, 0.1f, 5.0f)) pRingChanged = true;
	if (ImGui::Checkbox("UV Horizontal", &prIsUvHorizontal_)) pRingChanged = true;
	if (ImGui::ColorEdit4("Inner Color", prInnerColor_)) pRingChanged = true;
	if (ImGui::ColorEdit4("Outer Color", prOuterColor_)) pRingChanged = true;
	if (ImGui::SliderFloat("Start Angle", &prStartAngle_, 0.0f, 360.0f)) pRingChanged = true;
	if (ImGui::SliderFloat("End Angle", &prEndAngle_, 0.0f, 360.0f)) pRingChanged = true;
	if (ImGui::SliderFloat("Fade Angle", &prFadeAngle_, 0.0f, 180.0f)) pRingChanged = true;

	if (pRingChanged && myPartialRing_) {
		CG2::Engine::Model *model = myPartialRing_->GetModel();
		if (model) {
			model->InitializeRing(
				model->GetModelCommon(), prSubdivision_, prOuterRadius_, prInnerRadius_,
				prIsUvHorizontal_, { prInnerColor_[0], prInnerColor_[1], prInnerColor_[2], prInnerColor_[3] },
				{ prOuterColor_[0], prOuterColor_[1], prOuterColor_[2], prOuterColor_[3] },
				prStartAngle_, prEndAngle_, prFadeAngle_
			);
		}
	}
}
#endif

EnvironmentRenderer::EnvironmentRenderer() {
}

void EnvironmentRenderer::Initialize() {
	skybox_ = std::make_unique<CG2::Engine::Skybox>();
	skybox_->Initialize("resources/SkyBox.dds");

	particleManager_ = std::make_unique<CG2::Engine::ParticleManager>();
	particleManager_->Initialize(CG2::Engine::DirectXCommon::GetInstance());

	particleEmitter_ = std::make_unique<CG2::Engine::ParticleEmitter>("emitter1", Vector3{0.0f, 0.0f, 0.0f}, particleManager_.get());

	missileTrail_ = std::make_unique<CG2::Engine::Trail>();
	missileTrail_->Initialize(60);
	
	trailObject_ = std::make_unique<CG2::Engine::Object3d>();
	trailObject_->Initialize(CG2::Engine::Object3dCommon::GetInstance());

	myRing_ = std::make_unique<CG2::Engine::Primitive>();
	myRing_->Initialize(CG2::Engine::Object3dCommon::GetInstance(), CG2::Engine::PrimitiveType::Ring);
	myRing_->SetTranslate({ 0.0f, 0.0f, 0.0f });

	myPartialRing_ = std::make_unique<CG2::Engine::Primitive>();
	myPartialRing_->Initialize(CG2::Engine::Object3dCommon::GetInstance(), CG2::Engine::PrimitiveType::PartialRing);
	myPartialRing_->SetTranslate({ 0.0f, 0.0f, 0.0f });

	myCylinder_ = std::make_unique<CG2::Engine::Primitive>();
	myCylinder_->Initialize(CG2::Engine::Object3dCommon::GetInstance(), CG2::Engine::PrimitiveType::Cylinder);
	myCylinder_->SetTranslate({ 0.0f, 0.0f, 0.0f });
	myCylinder_->SetScale({ 2.0f, 2.0f, 2.0f });

	boundaryAlertPlane_ = std::make_unique<CG2::Engine::Primitive>();
	boundaryAlertPlane_->Initialize(CG2::Engine::Object3dCommon::GetInstance(), CG2::Engine::PrimitiveType::Plane);
}

void EnvironmentRenderer::Update(CG2::Engine::Camera* camera, bool advanceEffects) {
if (skybox_ && showSkybox_) {
		skybox_->Update(camera);
	}

	if (myRing_ && showNormalRing_) {

		if (advanceEffects) {
			ringTime_ += 0.05f;
		}

		myRing_->SetRotate({ 0.0f, 0.0f, 0.0f });
		myRing_->SetScale({ 2.0f, 2.0f, 1.0f });

		CG2::Engine::Model* ringModel = myRing_->GetModel();
		if (ringModel) {
			Vector3 uvScale = { 10.0f, 1.0f, 1.0f };
			Vector3 uvRotate = { 0.0f, 0.0f, 0.0f };
			Vector3 uvTranslate = { ringTime_ * 0.1f, 0.0f, 0.0f };

			CG2::Engine::MyMath math;
			Matrix4x4 uvTransform = math.MakeAffineMatrix(uvScale, uvRotate, uvTranslate);
			ringModel->SetUvTransform(uvTransform);
		}
		myRing_->Update();
	}

	if (myPartialRing_ && showPartialRing_) {

		if (advanceEffects) {
			pRingTime_ += 0.05f;
		}

		myPartialRing_->SetRotate({ 0.0f, 0.0f, pRingTime_ * -0.5f });
		myPartialRing_->SetScale({ 2.0f, 2.0f, 1.0f });

		CG2::Engine::Model* pRingModel = myPartialRing_->GetModel();
		if (pRingModel) {
			Vector3 uvScale = { 1.0f, 10.0f, 1.0f };
			Vector3 uvRotate = { 0.0f, 0.0f, 0.0f };
			Vector3 uvTranslate = { 0.0f, pRingTime_ * 0.1f, 0.0f };

			CG2::Engine::MyMath math;
			Matrix4x4 uvTransform = math.MakeAffineMatrix(uvScale, uvRotate, uvTranslate);
			pRingModel->SetUvTransform(uvTransform);
		}
		myPartialRing_->Update();
	}

	if (myCylinder_ && showCylinder_) {
		if (advanceEffects) {
			cylinderUVOffset_[0] += cylinderUVScrollSpeed_[0];
			cylinderUVOffset_[1] += cylinderUVScrollSpeed_[1];
		}

		CG2::Engine::Model* cModel = myCylinder_->GetModel();
		if (cModel) {
			Vector3 uvScale = { 1.0f, 1.0f, 1.0f };
			Vector3 uvRotate = { 0.0f, 0.0f, 0.0f };
			Vector3 uvTranslate = { cylinderUVOffset_[0], cylinderUVOffset_[1], 0.0f };
			
			CG2::Engine::MyMath math;
			Matrix4x4 uvTransform = math.MakeAffineMatrix(uvScale, uvRotate, uvTranslate);
			cModel->SetUvTransform(uvTransform);
			cModel->SetAlphaReference(cylinderAlphaReference_);
		}
		
		myCylinder_->SetTranslate({ cylinderPos_[0], cylinderPos_[1], cylinderPos_[2] });
		myCylinder_->SetScale({ cylinderScale_[0], cylinderScale_[1], cylinderScale_[2] });

		myCylinder_->Update();
	}

	if (advanceEffects) {
		particleManager_->Update(camera);
		particleEmitter_->Update();
	}
}

void EnvironmentRenderer::DrawBackground() {
if (skybox_ && showSkybox_) {
		skybox_->Draw();
	}
}

void EnvironmentRenderer::Draw() {
	
	if (missileTrail_ && trailObject_) {
		// trailObject draws the trail
	}

	CG2::Engine::Object3dCommon::GetInstance()->SetEffectDrawSettings();
	if (myRing_ && showNormalRing_) myRing_->Draw();
	if (myPartialRing_ && showPartialRing_) myPartialRing_->Draw();
	if (myCylinder_ && showCylinder_) myCylinder_->Draw();
	// Object3dCommon::GetInstance()->SetCommonDrawSettings();
if (particleManager_ && showParticles_) {
		particleManager_->Draw();
	}
}
