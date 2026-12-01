#pragma once
#include <string>
#include <cstdint>
#include <type_traits>

#include "HTTEngine/Graphics/Pipeline/RenderStates.h"
#include "HTTEngine/Math/Transform.h"

class ComponentUI;

// 3Dモデルを描くためのデータだけを持つ（カテゴリ：Rendering3D）。処理とGPUリソースは持たない。
struct ModelRendererComponent {
	uint32_t modelHandle = 0;   // 0は未選択（ModelManagerの採番は1から）
	uint32_t textureHandle = 0; // 0ならモデルのマテリアルのテクスチャを使う
	Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f}; // 物ごとの色（sRGB。RGBA 0〜1。マテリアルの色とテクスチャに掛ける）
	float intensity = 1.0f;                   // 明るさの倍率（色はそのまま。1 より大きいと HDR の明るさになり、ブルームで光る）
	Transform uvTransform;
	MaterialParams material;
	bool overrideMaterial = false;       // true：material を、読み込んだマテリアルの値の代わりに使う（全部のメッシュに同じ値）
	MaterialSlotOverrides slotOverrides; // マテリアルの名前ごとの上書き（名前が合うマテリアルだけ、色と自己発光を差し替える。overrideMaterial の後に掛ける）
	DissolveParams dissolve;             // 一部だけ消す（Amount 0 なら何もしない）
	ShadingType shadingType = ShadingType::Unlit;
	BlendMode blendMode = BlendMode::Normal;
	RasterizerType rasterizerType = RasterizerType::SolidBack;
	DepthMode depthMode = DepthMode::TestWrite;
	BillboardMode billboard = BillboardMode::None; // カメラの方を向かせる（Full / AxisY）
	bool receivesDecals = true;                    // false：デカールを受けない（箱の中にあっても塗られない。不透明なときだけ効く）
	bool castsShadows = true;                      // false: 影を落とさない
	bool enabled = true;
};

static_assert(std::is_trivially_copyable_v<ModelRendererComponent>);

// ===== マテリアルの名前ごとの上書き1つの見せ方（EngineComponents.cpp。保存と Inspector（ModelRendererEditor）で同じ物を使う）=====
void DescribeMaterialSlotOverride(ComponentUI& ui, MaterialSlotOverride& value);
// 一覧の要素の見出し（マテリアルの名前。折りたたんだままでも、どのマテリアルか分かるように）
std::string MakeMaterialSlotOverrideTitle(const MaterialSlotOverride& value);
