#include "2D/Sprite.h"
#include "2D/SpriteCommon.h"
#include "engine/Resource/TextureManager.h"

namespace {

template <typename T>
bool MapUploadBuffer(ID3D12Resource* resource, T*& mappedData) {
	mappedData = nullptr;
	if (!resource) {
		return false;
	}

	HRESULT hr = resource->Map(0, nullptr, reinterpret_cast<void**>(&mappedData));
	return SUCCEEDED(hr) && mappedData != nullptr;
}

}




namespace CG2::Engine {

void Sprite::Initialize(SpriteCommon *spriteCommon, const std::string &textureFilePath) {
	//引数で受け取ってメンバ変数に記録する
	spriteCommon_ = spriteCommon;

	math_ = std::make_unique<MyMath>();

	//頂点データ作成
	CreateVertexData();

	//マテリアルデータの作成
	CreateMaterialData();

	//座標変換行列データ作成
	CreateTransformationData();

	//単位行列を書き込んでいく
	CG2::Engine::TextureManager::GetInstance()->LoadTexture(textureFilePath); // ロード処理を追加
	textureIndex_ = CG2::Engine::TextureManager::GetInstance()->GetTextureIndexByFilePath(textureFilePath);

	textureFilePath_ = textureFilePath;

	//テクスチャサイズをイメージに合わせる
	AdjustTextureSize();
}

void Sprite::Update() {
	if (!spriteCommon_ || !math_ || !vertexData_ || !indexData_ || !transformationMatrixData_) {
		return;
	}

	float left = 0.0f - anchorPoint_.x;
	float right = 1.0f - anchorPoint_.x;
	float top = 0.0f - anchorPoint_.y;
	float bottom = 1.0f - anchorPoint_.y;

	//左右反転
	if (isFlipX_) {
		left = -left;
		right = -right;
	}

	//上下反転
	if (isFlipY_) {
		top = -top;
		bottom = -bottom;
	}

	const DirectX::TexMetadata &metadata = CG2::Engine::TextureManager::GetInstance()->GetMetaData(textureFilePath_);
	float texLeft = textureLeftTop_.x / metadata.width;
	float texRight = (textureLeftTop_.x + textureSize_.x) / metadata.width;
	float texTop = textureLeftTop_.y / metadata.height;
	float texBottom = (textureLeftTop_.y + textureSize_.y) / metadata.height;

	//頂点リソースにデータを書き込む

	//1枚目の三角形
	vertexData_[0].Position = { left,bottom,0.0f,1.0f };
	vertexData_[0].Texcoord = { texLeft,texBottom };
	vertexData_[0].normal = { 0.0f,0.0f,-1.0f };
	vertexData_[1].Position = { left,top,0.0f,1.0f };
	vertexData_[1].Texcoord = { texLeft,texTop };
	vertexData_[1].normal = { 0.0f,0.0f,-1.0f };
	vertexData_[2].Position = { right,bottom,0.0f,1.0f };
	vertexData_[2].Texcoord = { texRight,texBottom };
	vertexData_[2].normal = { 0.0f,0.0f,-1.0f };

	//2枚目の三角形
	vertexData_[3].Position = { right,top,0.0f,1.0f };
	vertexData_[3].Texcoord = { texRight,texTop };
	vertexData_[3].normal = { 0.0f,0.0f,-1.0f };

	//インデックスリソースにデータを書き込む
	indexData_[0] = 0;
	indexData_[1] = 1;
	indexData_[2] = 2;
	indexData_[3] = 1;
	indexData_[4] = 3;
	indexData_[5] = 2;

	//Transform情報を作る
	EulerTransform transform{ {1.0f,1.0f,1.0f},{0.0f,0.0f,0.0f},{0.0f,0.0f,0.0f} };
	transform.translate = { position_.x,position_.y,0.0f };
	transform.rotate = { 0.0f,0.0f,rotation_ };
	transform.scale = { size_.x,size_.y,1.0f };

	//TransformからWorldMatrixを作る
	Matrix4x4 worldMatrix = math_->MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);

	//ViewMatrixを作って単位行列を代入
	Matrix4x4 viewMatrix = math_->MakeIdentity4x4();
	//ProjectionMatrixを作って並行投影行列を書き込む
	Matrix4x4 projectionMatrix = math_->MakeOrthographicMatrix(0.0f, 0.0f, float(CG2::Engine::WinApp::GetClientWidth()), float(CG2::Engine::WinApp::GetClientHeight()), 0.0f, 100.0f);

	transformationMatrixData_->WVP = math_->Multiply(worldMatrix, math_->Multiply(viewMatrix, projectionMatrix));
	transformationMatrixData_->World = worldMatrix;
}

void Sprite::Draw() {
	if (!spriteCommon_ || !materialResource_ || !vertexResource_ || !indexResource_ || !transformationMatrixResource_) {
		return;
	}

	//マテリアルCBufferの場所を設定
	spriteCommon_->GetDxCommon()->GetCommandList()->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());

	//Spriteの描画
	spriteCommon_->GetDxCommon()->GetCommandList()->IASetVertexBuffers(0, 1, &vertexBufferView_);
	spriteCommon_->GetDxCommon()->GetCommandList()->IASetIndexBuffer(&indexBufferView_);

	//TransformationMatrixCbufferの場所を設定
	spriteCommon_->GetDxCommon()->GetCommandList()->SetGraphicsRootConstantBufferView(1, transformationMatrixResource_->GetGPUVirtualAddress());

	//SRVのDescriptorの先頭を設定
	spriteCommon_->GetDxCommon()->GetCommandList()->SetGraphicsRootDescriptorTable(2, CG2::Engine::TextureManager::GetInstance()->GetSrvHandleGPU(textureFilePath_));

	//描画
	spriteCommon_->GetDxCommon()->GetCommandList()->DrawIndexedInstanced(6, 1, 0, 0, 0);
}

void Sprite::TextureReplacement(const std::string &textureFilePath) {
	// テクスチャをロードする
	CG2::Engine::TextureManager::GetInstance()->LoadTexture(textureFilePath);
	// 差し替えたいテクスチャのインデックスを取得する
	uint32_t newIndex = CG2::Engine::TextureManager::GetInstance()->GetTextureIndexByFilePath(textureFilePath);
	// 自身のテクスチャインデックスを更新する
	textureIndex_ = newIndex;
}

Sprite::~Sprite() {

}

void Sprite::CreateVertexData() {
	vertexData_ = nullptr;
	indexData_ = nullptr;
	vertexBufferView_ = {};
	indexBufferView_ = {};

	//Sprite用の頂点リソースを作る
	vertexResource_ = spriteCommon_->GetDxCommon()->CreateBufferResource(sizeof(VertexData) * 6);

	//Index用の頂点リソースを作る
	indexResource_ = spriteCommon_->GetDxCommon()->CreateBufferResource(sizeof(uint32_t) * 6);
	if (!MapUploadBuffer(vertexResource_.Get(), vertexData_) || !MapUploadBuffer(indexResource_.Get(), indexData_)) {
		vertexResource_.Reset();
		indexResource_.Reset();
		vertexData_ = nullptr;
		indexData_ = nullptr;
		return;
	}
	
	//リソースの先頭のアドレスから使う
	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();

	//使用するリソースのサイズは頂点６つ分のサイズ
	vertexBufferView_.SizeInBytes = sizeof(VertexData) * 6;

	//1頂点あたりのサイズ
	vertexBufferView_.StrideInBytes = sizeof(VertexData);

	
	//リソースの先頭のアドレスから使う
	indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
	//使用するリソースのサイズはインデックス6つ分のサイズ
	indexBufferView_.SizeInBytes = sizeof(uint32_t) * 6;
	//インデックスはuint32_tとする
	indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
}

void Sprite::CreateMaterialData() {
	materialData_ = nullptr;

	//Sprite用のマテリアルリソースを作る
	materialResource_ = spriteCommon_->GetDxCommon()->CreateBufferResource(sizeof(Material));
	

	//書き込むためのアドレスを取得
	if (!MapUploadBuffer(materialResource_.Get(), materialData_)) {
		materialResource_.Reset();
		return;
	}
	//白で設定
	materialData_->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	materialData_->enableLighting = 0;
	materialData_->uvTransform = math_->MakeIdentity4x4();

	materialData_->shininess = 1.0f;
}

void Sprite::CreateTransformationData() {
	transformationMatrixData_ = nullptr;

	//TransformationMatrix用のリソースを作る
	transformationMatrixResource_ = spriteCommon_->GetDxCommon()->CreateBufferResource(sizeof(TransformationMatrix));

	//書き込むためのアドレスを取得
	if (!MapUploadBuffer(transformationMatrixResource_.Get(), transformationMatrixData_)) {
		transformationMatrixResource_.Reset();
		return;
	}
	//単位行列を書き込んでおく
	transformationMatrixData_->WVP = math_->MakeIdentity4x4();
	transformationMatrixData_->World = math_->MakeIdentity4x4();
}

void Sprite::AdjustTextureSize() {

	//テクスチャメタデータを取得
	const DirectX::TexMetadata &metadata = CG2::Engine::TextureManager::GetInstance()->GetMetaData(textureFilePath_);

	textureSize_.x = static_cast<float>(metadata.width);
	textureSize_.y = static_cast<float>(metadata.height);

	//画像サイズをテクスチャサイズに合わせる
	size_ = textureSize_;
}

} // namespace CG2::Engine
