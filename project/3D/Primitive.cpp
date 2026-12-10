#include "Primitive.h"
#include "3D/ModelManager.h"

namespace CG2::Engine {
namespace {
constexpr int kPrimitiveSphereSubdivision = 16;
constexpr int kPartialRingSubdivision = 64;
constexpr float kPartialRingOuterRadius = 1.2f;
constexpr float kPartialRingInnerRadius = 0.4f;
constexpr Vector4 kPartialRingInnerColor = { 1.0f, 1.0f, 0.0f, 0.0f };
constexpr Vector4 kPartialRingOuterColor = { 1.0f, 0.5f, 0.0f, 1.0f };
constexpr float kPartialRingStartAngleDegree = 0.0f;
constexpr float kPartialRingEndAngleDegree = 180.0f;
constexpr float kPartialRingFadeAngleDegree = 30.0f;
} // namespace

void Primitive::Initialize(Object3dCommon *object3dCommon, PrimitiveType type) {
	// 1. まずは親クラス(Object3d)の初期化を呼ぶ（これでCBVなどのリソースが作られる）
	Object3d::Initialize(object3dCommon);

	type_ = type;

	// 2. 指定されたタイプに合わせて、モデルを生成＆セットする
	switch (type_) {
	//------------平面------------
	case PrimitiveType::Plane:
		// ModelManagerに「Plane」という名前で平面を作ってもらう
		ModelManager::GetInstance()->CreatePlaneModel("Primitive_Plane");
		// 親クラス(Object3d)の機能を使ってモデルをセット
		SetModel("Primitive_Plane");
		break;
	//------------球体------------
	case PrimitiveType::Sphere:
		ModelManager::GetInstance()->CreateSphereModel("Primitive_Sphere", kPrimitiveSphereSubdivision);
		SetModel("Primitive_Sphere");
		break;
	//------------ボックス------------
	case PrimitiveType::Box:
		ModelManager::GetInstance()->CreateBoxModel("Primitive_Box");
		SetModel("Primitive_Box");
		break;
	//------------リング------------
	case PrimitiveType::Ring:
		ModelManager::GetInstance()->CreateRingModel("Primitive_Ring");
		SetModel("Primitive_Ring");
		break;
	//------------部分リング (三日月エフェクト)------------
	case PrimitiveType::PartialRing:
		// UVはV方向(false)、色は内側が透明(a=0)で外側が不透明(a=1)の黄色系、180度、両端30度フェード
		ModelManager::GetInstance()->CreateRingModel("Primitive_PartialRing",
			kPartialRingSubdivision, kPartialRingOuterRadius, kPartialRingInnerRadius,
			false, kPartialRingInnerColor, kPartialRingOuterColor,
			kPartialRingStartAngleDegree, kPartialRingEndAngleDegree, kPartialRingFadeAngleDegree);
		SetModel("Primitive_PartialRing");
		break;
	//------------円柱------------
	case PrimitiveType::Cylinder:
		ModelManager::GetInstance()->CreateCylinderModel("Primitive_Cylinder");
		SetModel("Primitive_Cylinder");
		if (GetModel()) {
			GetModel()->SetAlphaReference(0.0f); // Effect用に0以外discardしないように
		}
		break;
	//------------ライン------------
	case PrimitiveType::Line:
		ModelManager::GetInstance()->CreateLineModel("Primitive_Line");
		SetModel("Primitive_Line");
		break;
	//------------境界警告用平面------------
	case PrimitiveType::BoundaryAlertPlane:
		ModelManager::GetInstance()->CreatePlaneModel("Primitive_BoundaryAlertPlane");
		SetModel("Primitive_BoundaryAlertPlane");
		if (GetModel()) {
			GetModel()->SetTextureFilePath("resources/boundary_alert.png");
			GetModel()->SetAlphaReference(0.0f); // 透過対応は加算合成(EffectDrawSettings)に任せる
			GetModel()->SetEnableLighting(false); // 光源の影響を受けずに鮮やかな赤色を出す
		}
		break;
	}
}

} // namespace CG2::Engine
